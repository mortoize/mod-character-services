#include "CharacterServicePolicy.h"

#include <gtest/gtest.h>
#include <limits>

using namespace CharacterService;

TEST(CharacterServicePolicyTest, PricesFollowLevelAndUseExactCopperAtRoundingBoundary)
{
    Settings s;
    EXPECT_EQ(Price(s, Service::Name, 1), 3125u);
    EXPECT_EQ(Price(s, Service::Name, 40), 125000u);
    EXPECT_EQ(Price(s, Service::Name, 41), 128125u);
    EXPECT_EQ(Price(s, Service::Name, 80), 250000u);
    EXPECT_EQ(Price(s, Service::Appearance, 80), 500000u);
    EXPECT_EQ(Price(s, Service::Race, 80), 1000000u);
    EXPECT_EQ(Price(s, Service::Faction, 80), 2500000u);
    s.Dynamic = false;
    EXPECT_EQ(Price(s, Service::Race, 1), 1000000u);
}

TEST(CharacterServicePolicyTest, InvalidServiceLevelAndOverflowNeverProduceAPrice)
{
    Settings s;
    EXPECT_FALSE(Price(s, Service(4), 80));
    EXPECT_FALSE(Price(s, Service::Name, 0));
    EXPECT_FALSE(Price(s, Service::Name, 81));
    s.Gold[0] = 214748;
    EXPECT_EQ(Price(s, Service::Name, 80), 2147480000u);
    s.Gold[0] = 214749;
    EXPECT_FALSE(Price(s, Service::Name, 80));
    s.Gold[0] = std::numeric_limits<uint32_t>::max();
    EXPECT_FALSE(Price(s, Service::Name, 1));
}

TEST(CharacterServicePolicyTest, CurrencyPreservesAllUnitsAndOnlyDecoratesMoney)
{
    EXPECT_EQ(Money(0, true), "Free");
    EXPECT_EQ(Money(1, false), "1 copper");
    EXPECT_EQ(Money(100, false), "1 silver");
    EXPECT_EQ(Money(128125, false), "12 gold 81 silver 25 copper");
    EXPECT_EQ(Money(10000, true), "1 |TInterface\\MoneyFrame\\UI-GoldIcon:12:12:2:0|t");
    EXPECT_EQ(Money(101, true),
        "1 |TInterface\\MoneyFrame\\UI-SilverIcon:12:12:2:0|t 1 |TInterface\\MoneyFrame\\UI-CopperIcon:12:12:2:0|t");
    std::array<char const*, 4> names = {"Name change", "Appearance change", "Race change", "Faction change"};
    std::array<char const*, 4> summaries = {"Choose a new character name.", "Choose a new look.",
        "Choose an eligible race in your faction.", "Move to the other faction."};
    for (uint8_t i = 0; i < 4; ++i)
    {
        EXPECT_EQ(std::string(Name(Service(i))), names[i]);
        EXPECT_EQ(std::string(Summary(Service(i))), summaries[i]);
    }
}

TEST(CharacterServicePolicyTest, DisabledInvalidAndOverflowingOffersAreRejected)
{
    Settings s;
    EXPECT_FALSE(Offer(s, Service(255), 80, 1, 0));
    EXPECT_FALSE(Offer(s, Service::Name, 80, 0, 0));
    EXPECT_FALSE(Offer(s, Service::Name, 80, 1, std::numeric_limits<uint64_t>::max()));
    s.Services[0] = false;
    EXPECT_FALSE(Offer(s, Service::Name, 80, 1, 0));
    s.Enabled = false;
    EXPECT_FALSE(Offer(s, Service::Faction, 80, 1, 0));
}

TEST(CharacterServicePolicyTest, ConfirmationPersistsExactPriceOnceAndBlocksReplay)
{
    Settings s;
    Customer c{250001, 80, 42};
    auto q = *Offer(s, Service::Name, 80, 42, 100);
    int calls = 0;
    auto persist = [&](uint32_t balance, Service service)
    {
        ++calls;
        EXPECT_EQ(balance, 1u);
        EXPECT_EQ(service, Service::Name);
        return true;
    };
    EXPECT_EQ(Purchase(s, c, q, 159, persist), Result::Success);
    EXPECT_EQ(c.Money, 1u);
    EXPECT_TRUE(c.Pending);
    EXPECT_EQ(Purchase(s, c, q, 159, persist), Result::Invalid);
    EXPECT_EQ(calls, 1);
}

TEST(CharacterServicePolicyTest, RejectionsAndFailedCommitLeaveGoldAndPendingUnchanged)
{
    Settings s;
    Customer c{250000, 80, 42};
    auto q = *Offer(s, Service::Name, 80, 42, 100);
    int calls = 0;
    auto persist = [&](uint32_t, Service) { ++calls; return false; };
    EXPECT_EQ(Purchase(s, c, q, 160, persist), Result::Expired);
    c.Npc = 43;
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Invalid);
    c.Npc = 42;
    c.Pending = true;
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Pending);
    c.Pending = false;
    --c.Money;
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Funds);
    ++c.Money;
    EXPECT_EQ(calls, 0);
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Persistence);
    EXPECT_EQ(c.Money, 250000u);
    EXPECT_FALSE(c.Pending);
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Invalid);
    EXPECT_EQ(calls, 1);
}

TEST(CharacterServicePolicyTest, ReloadLevelAndPriceChangesRequireANewConfirmation)
{
    Settings s;
    Customer c{1000000, 80, 42};
    auto q = *Offer(s, Service::Name, 80, 42, 100);
    auto persist = [](uint32_t, Service) { ADD_FAILURE() << "Stale offer reached persistence"; return true; };
    ++s.Revision;
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Changed);
    --s.Revision;
    c.Level = 79;
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Changed);
    c.Level = 80;
    ++s.Gold[0];
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Changed);
    s.Services[0] = false;
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Disabled);
    EXPECT_EQ(c.Money, 1000000u);

    s.Services[0] = true;
    --s.Gold[0];
    s.Enabled = false;
    EXPECT_EQ(Purchase(s, c, q, 101, persist), Result::Disabled);
    EXPECT_EQ(c.Money, 1000000u);
    EXPECT_FALSE(c.Pending);
    EXPECT_FALSE(q.Consumed);
}

TEST(CharacterServicePolicyTest, EveryServiceCommitsItsOwnChoiceAndFreeServiceStillCommits)
{
    Settings s;
    for (uint8_t i = 0; i < 4; ++i)
    {
        s.Gold[i] = 0;
        Customer c{0, 80, 42};
        auto q = *Offer(s, Service(i), 80, 42, 100);
        EXPECT_EQ(Purchase(s, c, q, 100, [i](uint32_t balance, Service service)
        {
            EXPECT_EQ(balance, 0u);
            EXPECT_EQ(service, Service(i));
            return true;
        }), Result::Success);
        EXPECT_TRUE(c.Pending);
        EXPECT_EQ(c.Money, 0u);
    }
}
