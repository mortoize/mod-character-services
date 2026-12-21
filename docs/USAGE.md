# Character Services

Purchase a name, appearance, race or faction change from NPC **390011**.
The English conversation explains each service, displays its exact price and asks
for confirmation. Descriptions and status messages are body text; only available
operations appear as actions. Service artwork is removed. Small native currency
icons are optional.

## Player flow

1. Choose a service and review its explanation and price.
2. Confirm payment, or return without spending gold. When funds are insufficient,
   the payment action is absent, while the price remains visible in the body.
3. After successful purchase, log out to character selection to apply the change.
   The NPC explains the pending service and does not sell another one meanwhile.

Race and faction conversions use the core's existing character-selection workflow;
class/race restrictions and the core's conversions still apply. A purchased pending
change is not an immediate in-world transformation.

## Installation and updates

The priced review body uses the companion core `PlayerMenu::SendGossipMenuText` API
(see the PlayerBots core fork integration notes).

Place the module under `modules/mod-character-services`, rerun the normal CMake
configuration and build. The module registers its source, config and unit tests
through `CMakeLists.txt`; a clean build is unnecessary. The normal world database
updater imports the new dated `npc_text` migration as well as the existing base SQL.
It does not replace existing NPC spawns or template configuration.

Copy `character_services.conf.dist` to `character_services.conf` in the server's
configuration directory. Spawn the NPC with `.npc add 390011` if needed.

## Configuration

Existing enable switches, gold prices and level scaling remain supported. Default
prices at level 80 are 25 / 50 / 100 / 250 gold. With dynamic pricing, exact copper
is `floor(baseGold * 10000 * level / 80)` for levels 1–80. This also fixes floating
point rounding at levels such as 41. A zero price is free; prices above 214748 gold
are rejected and the affected service is disabled with an error log.

- `CharacterServices.UI.DetailedMenu = 1`: adds a short explanation to each service action.
- `CharacterServices.UI.MoneyIcons = 1`: decorates only the price with small currency icons; 0 uses words.

## Payment consistency

A quote belongs to one player, NPC, level and configuration revision, expires after
60 seconds and can be consumed once. A reload or level/price change requires fresh
confirmation. The pending login flag and new money balance are committed in one
prepared-statement transaction before player memory changes. A failed commit leaves
both unchanged. Player memory receives the exact committed balance through `SetMoney`,
so a second mutable money-delta hook cannot change the confirmed price. This rare purchase path waits for the database result on the caller
thread; it never retains a `Player*` across an asynchronous callback.

## Validation

`CharacterServicePolicyTest` covers exact and overflowing prices, all currency units,
disabled services, expired/changed quotes, insufficient funds, replay, persistence
failure, all four service choices and free purchases. The adapter is compiled as part
of the complete PlayerBots worldserver build. Client-side presentation and actual
character-selection conversions should also be checked with a 3.3.5a client.

The fork's standalone [CI workflow](https://github.com/mortoize/mod-character-services/blob/main/docs/CI.md) uses exact companion Playerbots
core/module pins and checks that all eight policy tests actually execute. Build
logs, source pins and test reports are retained as workflow artifacts.

The [runtime acceptance report](https://github.com/mortoize/mod-character-services/blob/main/docs/ACCEPTANCE.md) records real gossip, payment,
logout and simultaneous-player quote checks, separately from client acceptance.
