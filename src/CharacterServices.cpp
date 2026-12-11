/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "CharacterServicePolicy.h"

#include "Config.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "GossipDef.h"
#include "Log.h"
#include "NPCHandler.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "ScriptedGossip.h"

#include <chrono>
#include <mutex>
#include <unordered_map>

namespace
{
using namespace CharacterService;
constexpr uint32 ReviewBase = 100;
constexpr uint32 PurchaseAction = 200;
constexpr uint32 BackAction = 201;
std::mutex StateMutex;
Settings Configuration;
std::unordered_map<uint64, Quote> Offers;
constexpr std::array<AtLoginFlags, 4> Flags = {AT_LOGIN_RENAME, AT_LOGIN_CUSTOMIZE, AT_LOGIN_CHANGE_RACE, AT_LOGIN_CHANGE_FACTION};

uint64 Now()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

Settings GetSettings()
{
    std::lock_guard<std::mutex> guard(StateMutex);
    return Configuration;
}

std::optional<Service> Pending(Player const* player)
{
    for (std::size_t i = 0; i < Flags.size(); ++i)
        if (player->HasAtLoginFlag(Flags[i]))
            return static_cast<Service>(i);

    return std::nullopt;
}

void Show(Player* player, Creature* creature, uint32 text, std::string const& suffix = {})
{
    if (suffix.empty())
        SendGossipMenuFor(player, text, creature->GetGUID());
    else
    {
        GossipText const* body = sObjectMgr->GetGossipText(text);
        std::string explanation = body ? body->Options[0].Text_0 : "Review your character service before confirming.";
        player->PlayerTalkClass->SendGossipMenuText(creature->GetGUID(), explanation + suffix);
    }
}

void Main(Player* player, Creature* creature)
{
    ClearGossipMenuFor(player);
    {
        std::lock_guard<std::mutex> guard(StateMutex);
        Offers.erase(player->GetGUID().GetRawValue());
    }
    if (auto pending = Pending(player))
    {
        Show(player, creature, TextBase + 5 + uint32(*pending));
        return;
    }

    auto settings = GetSettings();
    if (!settings.Enabled)
    {
        Show(player, creature, TextBase + 9);
        return;
    }

    for (uint32 i = 0; i < Flags.size(); ++i)
    {
        auto service = Service(i);
        auto offer = Offer(settings, service, player->GetLevel(), creature->GetGUID().GetRawValue(), Now());
        if (!offer)
            continue;

        std::string label = std::string(Name(service)) + " - " + Money(offer->Copper, settings.MoneyIcons);
        if (settings.DetailedMenu)
            label += std::string("\n|cff65472c") + Summary(service) + "|r";

        AddGossipItemFor(player, GOSSIP_ICON_CHAT, label, GOSSIP_SENDER_MAIN, ReviewBase + i);
    }
    Show(player, creature, player->PlayerTalkClass->GetGossipMenu().Empty() ? TextBase + 9 : TextBase);
}

void Review(Player* player, Creature* creature, Service service)
{
    ClearGossipMenuFor(player);
    if (Pending(player))
    {
        Main(player, creature);
        return;
    }

    auto settings = GetSettings();
    auto quote = Offer(settings, service, player->GetLevel(), creature->GetGUID().GetRawValue(), Now());
    if (!quote)
    {
        Main(player, creature);
        return;
    }

    {
        std::lock_guard<std::mutex> guard(StateMutex);
        Offers.insert_or_assign(player->GetGUID().GetRawValue(), *quote);
    }
    bool affordable = player->HasEnoughMoney(quote->Copper);
    bool const available = affordable && player->IsAlive() && !player->IsInCombat();
    if (available)
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Confirm purchase - " + Money(quote->Copper, settings.MoneyIcons),
            GOSSIP_SENDER_MAIN, PurchaseAction);

    AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back", GOSSIP_SENDER_MAIN, BackAction);
    std::string status;
    if (!player->IsAlive())
        status = "\nYou must be alive to purchase a change.";
    else if (player->IsInCombat())
        status = "\nLeave combat before confirming a purchase.";
    else if (!affordable)
        status = "\nYou do not have enough gold for this service.";
    Show(player, creature, TextBase + 1 + uint32(service),
        "\n\nPrice: " + Money(quote->Copper, settings.MoneyIcons) + status);
}

bool Persist(Player* player, uint32 money, Service service)
{
    auto transaction = CharacterDatabase.BeginTransaction();
    auto* gold = CharacterDatabase.GetPreparedStatement(CHAR_UDP_CHAR_MONEY);
    gold->SetData(0, money);
    gold->SetData(1, player->GetGUID().GetRawValue());
    transaction->Append(gold);
    auto* flag = CharacterDatabase.GetPreparedStatement(CHAR_UPD_ADD_AT_LOGIN_FLAG);
    flag->SetData(0, uint16(Flags[uint32(service)]));
    flag->SetData(1, player->GetGUID().GetCounter());
    transaction->Append(flag);

    // This infrequent purchase waits for one commit boundary before changing the player's memory.
    auto callback = CharacterDatabase.AsyncCommitTransaction(transaction);
    return callback.m_future.get();
}
}

class CharacterServices : public CreatureScript
{
public:
    CharacterServices() : CreatureScript("character_services") { }

    bool OnGossipHello(Player* player, Creature* creature) override
    {
        Main(player, creature);
        return true;
    }

    bool OnGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action) override
    {
        if (sender != GOSSIP_SENDER_MAIN)
            return true;

        if (action == BackAction)
            Main(player, creature);
        else if (action >= ReviewBase && action < ReviewBase + Flags.size())
            Review(player, creature, Service(action - ReviewBase));
        else if (action == PurchaseAction)
        {
            ClearGossipMenuFor(player);
            std::optional<Quote> quote;
            {
                std::lock_guard<std::mutex> guard(StateMutex);
                auto it = Offers.find(player->GetGUID().GetRawValue());
                if (it != Offers.end())
                {
                    quote = it->second;
                    Offers.erase(it);
                }
            }
            if (!quote || player->IsInCombat() || !player->IsAlive())
            {
                AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back", GOSSIP_SENDER_MAIN, BackAction);
                Show(player, creature, TextBase + 11);
                return true;
            }

            Customer customer{player->GetMoney(), player->GetLevel(), creature->GetGUID().GetRawValue(), bool(Pending(player))};
            Result result = Purchase(GetSettings(), customer, *quote, Now(),
                [player](uint32 money, Service service) { return Persist(player, money, service); });
            if (result == Result::Success)
            {
                // Publish exactly the committed balance; a mutable money-delta hook must not reprice it.
                player->SetMoney(customer.Money);
                player->SetAtLoginFlag(Flags[uint32(quote->Kind)]);
                Show(player, creature, TextBase + 5 + uint32(quote->Kind));
            }
            else if (result == Result::Changed || result == Result::Expired)
                Review(player, creature, quote->Kind);
            else if (result == Result::Pending || result == Result::Disabled)
                Main(player, creature);
            else
            {
                AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back", GOSSIP_SENDER_MAIN, BackAction);
                Show(player, creature, result == Result::Funds ? TextBase + 10 : TextBase + 11);
            }
        }
        return true;
    }
};

class CharacterServicesConfig : public WorldScript
{
public:
    CharacterServicesConfig() : WorldScript("CharacterServicesConfig", {WORLDHOOK_ON_AFTER_CONFIG_LOAD}) { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        Settings settings;
        settings.Enabled = sConfigMgr->GetOption<bool>("CharacterServices.Enable", true);
        settings.Dynamic = sConfigMgr->GetOption<bool>("CharacterServices.DynamicCost.Enable", true);
        settings.DetailedMenu = sConfigMgr->GetOption<bool>("CharacterServices.UI.DetailedMenu", true);
        settings.MoneyIcons = sConfigMgr->GetOption<bool>("CharacterServices.UI.MoneyIcons", true);
        std::array<char const*, 4> keys = {"NameChange", "AppearanceChange", "RaceChange", "FactionChange"};
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            settings.Services[i] = sConfigMgr->GetOption<bool>(std::string("CharacterServices.") + keys[i] + ".Enable", true);
            settings.Gold[i] = sConfigMgr->GetOption<uint32>(std::string("CharacterServices.Cost.") + keys[i], settings.Gold[i]);
            if (!Price(settings, Service(i), 80))
            {
                settings.Services[i] = false;
                LOG_ERROR("module", "CharacterServices: invalid {} cost; service disabled", keys[i]);
            }
        }
        std::lock_guard<std::mutex> guard(StateMutex);
        settings.Revision = Configuration.Revision + 1;
        Configuration = settings;
    }
};

class CharacterServicesCleanup : public PlayerScript
{
public:
    CharacterServicesCleanup() : PlayerScript("CharacterServicesCleanup", {PLAYERHOOK_ON_LOGOUT}) { }

    void OnPlayerLogout(Player* player) override
    {
        std::lock_guard<std::mutex> guard(StateMutex);
        Offers.erase(player->GetGUID().GetRawValue());
    }
};

void AddCharacterServicesScripts()
{
    new CharacterServices();
    new CharacterServicesConfig();
    new CharacterServicesCleanup();
}
