# Issue tracker (experimental branch)

Upstream issues this branch works on, with the commits and their state. Commit messages on this branch name issues
as "issue 1234" (no hash), so nothing is linked on GitHub until a change is proposed upstream; this file is the index.
Some earlier commits still say "Fixes #N"/"Refs #N" (already linked; history not rewritten).

State: **done** = fixed on this branch, needs an in-game check; **partial** = part of it, see notes.

| Issue | Title | State | Commits |
|---|---|---|---|
| 159 | BUG: Brick-by-brick models are deleted instead of put away | done | `6ce261c5` fix: brick by brick and model placement work the way the client expects |
| 185 | BUG: Assembly Engineer Fortress Knockback | partial | `2d76c81b` feat: server side knockback for AI moved objects |
| 215 | ENH: Bring chat filter closer to Live | partial | `c1bcda8d` fix(chat-filter): portable .dcf hashing, block list phrases; `b279d187` shipped blocklist.dcf in the portable format; `cef170ae` dashboard phrases. The block list works on every platform and takes phrases; the rest of the issue is open<br>`99847f05` fix(chat-filter): rejected spans leave out the punctuation after a word, as live's did (issue 215). Symbol-only pieces, numbers and abbreviations: no live evidence yet |
| 225 | ENH: "bind_ip" config option | done | `e36f894f` feat: bind_ip setting for the server sockets |
| 257 | EH: Crux Prime shields stun instead of knockback | done | `2d76c81b` feat: server side knockback for AI moved objects |
| 307 | Spider Queen scream on spiderling death | done | `4900f11c` fix(scripts): the Spider Queen screams from the mountain when a spiderling dies (issue 307) |
| 536 | BUG: Pet Bouncer incomplete implementation | done | `4b13c98f` fix(pets): pet bouncers wait for the owner and cost imagination<br>`bcc47ca2` wire: add the Help game message |
| 537 | BUG: Pet Digs missing interaction step and imagination cost | done | `eb7370ba` fix(pets): pet digs wait for the owner and cost imagination<br>`bcc47ca2` wire: add the Help game message |
| 539 | BUG: Client thinks pet is active after automatically de-spawning | done | `f53ca094` fix(pets): the backpack lets go of a pet that went away on its own |
| 546 | BUG: (Most?) spawned Pets don't play their summoning/hibernating Animation/VFX/Audio | done | `d1e0f215` fix(pets): summoned pets play their spawn animation and effect |
| 547 | BUG: Pet Taming Mini-Game uses poor/invalid positions | done | `6819c670` fix(pets): place the taming minigame where live did |
| 596 | BUG: Crux Prime Computer does not respawn if it is killed by an Area of Effect attack | done | `b3166865` fix: Crux Prime dropship computer respawns and no longer crashes |
| 611 | Venture Vision not shown on the minimap after logging in | done | `154ff1f1` fix(minimap): venture vision shows again after logging in (issue 611) |
| 622 | PERF: Behavior caching | done | `1a85497e` perf(cdclient): BehaviorParameter as sorted 12-byte rows (issue 622) (8.86 MB to 2.16 MB per world, lookups 18x faster) |
| 636 | BUG: Reputation system not working correctly on Properties | done | `d95eab12` feat: property reputation from visitors, resistant to farming |
| 637 | BUG: Today's Top Properties not showing any properties | done | `d95eab12` feat: property reputation from visitors, resistant to farming |
| 639 | ENH: Implement saving checks to prevent overwriting of saves | done | `341ce89a` feat: refuse stale character saves with a save generation |
| 691 | Tracking Issue: Hardcoded Content | partial | `fec4159e` refactor: modular build items and root part come from ModularBuildComponent<br>`d4a1a993` refactor: power-up statistics come from the power-up's pickup skill<br>`e44eaf18` refactor: item set passive abilities come from the CDClient and item scripts |
| 746 | Tracking Issue: Missing Scripts | partial | `4ad7ddd9` feat: add missing force field, jetpack NPC and Skullkin volume scripts<br>`5a71b43c` feat(scripts): Portabello citizens and the construction dirt drop (issue 746). The released zones have no script left without a C++ version; the unreleased ones (NS shooting gallery 1202, battlefield 1802 bubble statue, GF survival, FV siege) wait |
| 760 | BUG: Steps to Nimbus Station Imagination brick show no animation | done | `6327b03a` fix(scripts): NS concert stage platforms slide out and back on their path (issue 760) |
| 764 | BUG: Driving the wrong way does not warp you back | done | `6febb6d6` fix(racing): put racers going the wrong way back on the track |
| 815 | BUILD: Cannot use spaces in install path | done | `9fe98e22` fix(build): the server builds and starts from a folder with spaces in its path (issue 815) |
| 916 | BUG: Player PvP flag Checks are inconsistent | partial | `1619979b` fix(pvp): players on the same minigame team are not PvP targets (issue 916). Absorb blocking damage is the absorb working |
| 917 | Everlasting items refill twice | done | `45f9ffdf` fix(combat): area attacks handle each target once, in the client's order (issues 917, 1189) |
| 928 | WSL CMake packages | done | `6335c87f` docs: CMake from Kitware's repository without apt-key (issue 928) |
| 943 | ENH: Add config option for charging property rent | done | `680615ba` feat: optional property rent |
| 957 | Username approved popup | partial | `57925d1e` feat(moderation): a name decision shows as a popup to the player, as live did (issue 957) (online players; offline players not told at next login). Offline: an approval shows at the next character list (name set, pending name cleared)<br>`0b1bdcc0` feat(moderation): a rejected name asks the player for a new one at the next login (issue 957) |
| 960 | ENH: Make use of `minNumRequired` when deleting items | done | `02108055` feat(inventory): enforce DeletionRestrictions when deleting items |
| 964 | Monument tall elevator rises too soon | done | `6ff42bf3` fix(moving platform): a mover started at a waypoint waits there first (issue 964); `83f321be` movers run on the server as live did |
| 1021 | BUG: Crux Prime daily mission objectives for smashables don't always complete | partial | `b9d5ef99` fix: Skullkin drill credits the player who breaks it |
| 1045 | TacArc not deserialized correctly | done | `3300784c` fix(combat): TacArc targets are read and written in the client's order (issue 1045) |
| 1113 | ENH: Add data validation to user editable strings in .ini's | partial | `040d7ec0` fix: ignore whitespace around config keys and values<br>`9ee1431a` feat(master): say which folder setting is wrong at startup (issue 1113) |
| 1127 | BUG: Enemies at Cavalry Hill take 1 damage from too far away on spawn | done | `5d3c2e6f` fix: filter physics volumes like the client's collision groups |
| 1129 | BUG: Vendor selling window does not replicate live behavior | done | `c759bd1a` fix(vendor): keep 27 buyback items and drop the oldest |
| 1179 | BUG: enemies aren't affected by speed alterations | done | `86ee6de5` fix: slows and speed buffs change enemy movement speed |
| 1189 | Shinobi charge double imagination with a magnet | done | `45f9ffdf` fix(combat): area attacks handle each target once, in the client's order (issues 917, 1189) |
| 1197 | ENH: Change Raknet::BitStream::Write() to not deep copy when writing | done | `d8d68cd3` perf(net): fixed-size strings are written without a second copy (issue 1197)<br>`31372f46` perf(net): BitStream::Write takes its value by reference (issue 1197) |
| 1230 | ENH: Logging fixes | done | Already on `main`: `59421824` feat: Abstract Logger and simplify code (printing in `Writer::Log`, setup in `Logger::vLog`) |
| 1256 | Red Blocks piano position | done | `c120be0b` fix(scripts): concert instruments place the player as live did (issue 1256) |
| 1332 | ENH: make saving code safer | partial | `4443d981` fix: read character flags the way they are written again<br>`d671d266` fix: character xml load and save no longer crash on bad data |
| 1352 | Fall under the world in the lightning garden | done | `e5d61ee9` fix(scripts): lightning garden orbs knock players back again (issue 1352); `83f321be` movers run on the server as live did |
| 1428 | BUG: enemies, summons etc stay aggro'd onto other entities that have died | done | `363e02e9` fix: enemies and summons drop targets that have died |
| 1517 | ENH: AMF3 over-the-wire optimization | done | `56eead3c` perf(amf): write repeated AMF3 strings by reference, as live did (issue 1517) |
| 1563 | ENH: Admin defined "contraband" detection and removal | done | `b2403b09` feat: contraband list with flagging and optional removal |
| 1565 | BUG: Removing Brick from Property | done | `6ce261c5` fix: brick by brick and model placement work the way the client expects |
| 1568 | `delete this` in Item | done | `585e2a6a` fix(inventory): a removed item is freed by its inventory, not by itself (issue 1568) |
| 1632 | BUG: Getting kicked/disconnected while in Brick-By-Brick building mode causes the currently selected model to be wiped | done | `6ce261c5` fix: brick by brick and model placement work the way the client expects<br>`9256b31b` feat(db): bbb_autosave table for the client's BBB autosave |
| 1970 | Spider Queen stuck in ground slam animation | done | `990cc74a` fix(scripts): Spider Queen specials follow her stage and wait out the smash (issue 1970) |
| 1971 | BUG: Avant Gardens Survival boundary incorrectly triggers | partial | `5d3c2e6f` fix: filter physics volumes like the client's collision groups |
| 2016 | Spider Queen multi-shot broken | done | `300932c6` fix(scripts): Spider Queen rapid fire sweeps the three zone target groups around a player (issue 2016)<br>`5dba7d51` fix(scripts): Spider Queen rain of fire hits two spots in each outer ring (issue 2016) |
| 2035 | BUG: Unbounded AMF3 associative-array entries use predictable hashing (potential HashDoS) | done | `8a2ccb1a` fix: bound AMF3 decoding and stop hashing client keys |

## Unconfirmed, no cause found

Tried without a repro; the code below was read and nothing wrong was found. Each needs steps or a capture.

- 745 (mermaid heads with a siren mission active): missions 701 to 704 are GATHER tasks for the head (6912) and the
  headless mannequin (8566), added by the jailkeep; the siren missions (383, 541) are quick build tasks for 6685/6686
  and touch no items. GATHER counting on pick up and removal reads right.
- 971 (Portabello bouncer into a death plane): the only kill volume in the map is the shark trigger (LOT 4734, a
  scaled 10x1x5 box); its top is at y 198 and every bouncer target is above y 207.
- 981 (armor charge up lowers armor): Repair adds the armor, capped at the maximum, and serializes; nothing lowers it.
  The drop is the client taking the server's value; area attacks now handle each target once (`45f9ffdf`).
- 988 (Monastery sound): the Monastery scripts' audio emitters (falling tiles, spinners, catapults, arrows) are stopped
  the way the live scripts stop them; no music cues are sent from the server.
- 1609 (stuck in faction skills): a spawn under a duration ends at that duration; the fortress pushes and pops the same
  stun and immunities as live.
- 1971 (AGS boundary): the fog pushes are SetPhysicsVolumeEffect Push volumes, which the client applies with its own
  shapes; the server only sends the effect. The volume filter (`5d3c2e6f`) and turning boxes (`edb35e75`) are in.
- 166 (untamed pets' skills): see "Waiting on other work".
- 1033 (shield stays): the absorb ends on its timer and the server echoes the skill sync for the whole delay.
- 1021 (quarry dailies): accepting sends NotifyMission; task updates are absolute with the client's mask.
- 776 (attackable fireballs): the server builds no projectile objects, and nothing references the fireball LOT.

## Waiting on other work

- Pets 166 (untamed dragons and skunks don't use their skills): not fixed. Their combat AI, NPC combat skill and
  hostile faction are set up by DamagingPets; nothing wrong could be found without watching it in game.
- Pet scripts' group TODOs: the panda and crab now leave their spawn groups (`68bb1dc6`); the dig and object pet
  scripts' live versions are not shipped with the client, so theirs stay.
- Property behaviors 803, floating models 983: not started.
- Ape anchor 1921 (no loot from LOT 7549): parked by the maintainer; the live loot rule is not known.
