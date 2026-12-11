/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef CHARACTER_SERVICE_POLICY_H
#define CHARACTER_SERVICE_POLICY_H

#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>

namespace CharacterService
{
enum class Service : std::uint8_t { Name, Appearance, Race, Faction };
constexpr std::uint32_t TextBase = 39001100;
struct Settings
{
    bool Enabled = true;
    bool Dynamic = true;
    bool DetailedMenu = true;
    bool MoneyIcons = true;
    std::array<bool, 4> Services = {true, true, true, true};
    std::array<std::uint32_t, 4> Gold = {25, 50, 100, 250};
    std::uint64_t Revision = 0;
};
struct Quote
{
    Service Kind;
    std::uint32_t Copper;
    std::uint8_t Level;
    std::uint64_t Revision;
    std::uint64_t Npc;
    std::uint64_t Expires;
    bool Consumed = false;
};
struct Customer
{
    std::uint32_t Money;
    std::uint8_t Level;
    std::uint64_t Npc;
    bool Pending = false;
};
enum class Result { Success, Disabled, Invalid, Pending, Expired, Changed, Funds, Persistence };

inline std::optional<std::uint32_t> Price(Settings const& settings, Service service, std::uint8_t level)
{
    auto index = static_cast<std::size_t>(service);
    if (index >= settings.Gold.size() || !level || level > 80)
        return std::nullopt;

    std::uint64_t amount = std::uint64_t(settings.Gold[index]) * 10000;
    if (amount > 2147483647)
        return std::nullopt;

    if (settings.Dynamic)
        amount = amount * level / 80;

    return static_cast<std::uint32_t>(amount);
}

inline std::optional<Quote> Offer(Settings const& settings, Service service, std::uint8_t level,
    std::uint64_t npc, std::uint64_t now)
{
    auto price = Price(settings, service, level);
    if (!settings.Enabled || !price || !settings.Services[static_cast<std::size_t>(service)] || !npc
        || now > std::numeric_limits<std::uint64_t>::max() - 60)
        return std::nullopt;

    return Quote{service, *price, level, settings.Revision, npc, now + 60};
}

inline Result Purchase(Settings const& settings, Customer& customer, Quote& quote, std::uint64_t now,
    std::function<bool(std::uint32_t, Service)> const& persist)
{
    auto price = Price(settings, quote.Kind, customer.Level);
    if (!price || quote.Consumed || !quote.Npc || quote.Npc != customer.Npc)
        return Result::Invalid;

    if (!settings.Enabled || !settings.Services[static_cast<std::size_t>(quote.Kind)])
        return Result::Disabled;

    if (customer.Pending)
        return Result::Pending;

    if (now >= quote.Expires)
        return Result::Expired;

    if (quote.Revision != settings.Revision || quote.Level != customer.Level || quote.Copper != *price)
        return Result::Changed;

    if (customer.Money < quote.Copper)
        return Result::Funds;

    quote.Consumed = true;
    if (!persist || !persist(customer.Money - quote.Copper, quote.Kind))
        return Result::Persistence;

    customer.Money -= quote.Copper;
    customer.Pending = true;
    return Result::Success;
}

inline std::string Money(std::uint32_t copper, bool icons)
{
    if (!copper)
        return "Free";

    std::array<std::uint32_t, 3> amounts = {copper / 10000, copper % 10000 / 100, copper % 100};
    std::array<char const*, 3> units = {"gold", "silver", "copper"};
    std::array<char const*, 3> textures = {"Gold", "Silver", "Copper"};
    std::string text;
    for (std::size_t i = 0; i < amounts.size(); ++i)
    {
        if (!amounts[i])
            continue;

        if (!text.empty())
            text += " ";

        text += std::to_string(amounts[i]);
        if (icons)
            text += std::string(" |TInterface\\MoneyFrame\\UI-") + textures[i] + "Icon:12:12:2:0|t";
        else
            text += std::string(" ") + units[i];
    }
    return text;
}

inline char const* Name(Service service)
{
    static constexpr std::array<char const*, 4> Names = {"Name change", "Appearance change", "Race change", "Faction change"};
    auto index = static_cast<std::size_t>(service);
    return index < Names.size() ? Names[index] : "Unknown service";
}
inline char const* Summary(Service service)
{
    static constexpr std::array<char const*, 4> Summaries = {"Choose a new character name.", "Choose a new look.",
        "Choose an eligible race in your faction.", "Move to the other faction."};
    auto index = static_cast<std::size_t>(service);
    return index < Summaries.size() ? Summaries[index] : "";
}
}
#endif
