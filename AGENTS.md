# AGENTS.md

Guidance for AI coding agents working on **DarkflameServer** (DLU), a C++20 server emulator for LEGO Universe. Licensed AGPL-3.0.

You are a programmer for a video game server. Never trust client inputs. Always check bounds on anything a client says that can be used on the server, no matter where it goes. Assume malicious intent someone can exploit when making changes. See #Security for more details.

The rules below come from [CONTRIBUTING.md](CONTRIBUTING.md), [.editorconfig](.editorconfig), and the conventions used in the code. **Where a file's existing style differs from these rules, follow the file. Consistency matters more than correctness.**

---

## Repository Layout

| Directory | Purpose |
|---|---|
| `dAuthServer/` | Auth server entry point and login flow |
| `dChatServer/` | Chat server: players, teams, ignore lists, chat web API |
| `dChatFilter/` | Chat profanity filtering |
| `dCommon/` | Shared utilities: `GeneralUtils`, `Logger`, `NiPoint3`, `NiQuaternion`, AMF, config, `Game.h` globals |
| `dCommon/dEnums/` | Existing shared enums, one per file (`eXxx.h`). **Do not add new enums here** |
| `dDatabase/GameDatabase/` | Game DB abstraction: `ITables/` interfaces, `MySQL/`, `SQLite/`, `TestSQL/` implementations |
| `dDatabase/CDClientDatabase/` | Read-only client data (`CDClientManager`, `CDClientTables/CDXxxTable`) |
| `dGame/` | Core game logic: `Entity`, `EntityManager`, `Character`, `User` |
| `dGame/dComponents/` | Entity components (`XxxComponent`) |
| `dGame/dGameMessages/` | Game messages (legacy `GameMessages::SendXxx` and struct-based `GameMessages::GameMsg`) |
| `dGame/dBehaviors/`, `dMission/`, `dInventory/`, `dPropertyBehaviors/` | Feature subsystems |
| `dGame/dUtilities/` | `SlashCommandHandler`, `SlashCommands/`, loot, mail, etc. |
| `dMasterServer/` | Master server: instance/zone management |
| `dNavigation/` | Navmesh and pathfinding (Recast/Detour) |
| `dNet/` | Networking layer on RakNet, packet handlers |
| `dPhysics/` | Server-side physics |
| `dScripts/` | C++ replacements for the client's Lua scripts |
| `dServer/` | Shared server bootstrap |
| `dWeb/` | Embedded HTTP server |
| `dWorldServer/` | World server entry point (`WorldServer.cpp`) |
| `dZoneManager/` | Zone/level/spawner loading |
| `migrations/` | SQL migrations (`dlu/mysql`, `dlu/sqlite`, `cdserver`) |
| `tests/` | GoogleTest suites (`dCommonTests`, `dGameTests`) |
| `thirdparty/` | Vendored dependencies. **Do not modify** |
| `build/` | Build output. **Do not edit** |

---

## Building and Testing

- CMake with presets in [CMakePresets.json](CMakePresets.json), for example `default`, `windows-msvc`, `gnu-config`, and `clang-config`. On Linux you can also run `./build.sh`.
- [CMakeVariables.txt](CMakeVariables.txt) holds the project version and build toggles, such as `ENABLE_TESTING`.
- **CMake source lists are explicit, not globbed.** When you add a `.cpp`, add it to that directory's `CMakeLists.txt`.
- Tests use GoogleTest under `tests/`. Run them with `ctest` from the build directory.
- **Integration testing in a real game client is required for every change, no matter who or what made it.** Unit tests are welcome but never enough on their own. Run the server, connect with the LEGO Universe client, and check the change in game.
- **If you cannot play the game to verify the change, do not create a pull request.** This applies to AI agents too: say that the change still needs in-client testing and leave the PR to a human who can test it.

---

## Coding Standards

### Language
- **C++20**. Use modern features (`std::ranges`/`std::views`, `contains`, `std::erase_if`, concepts, designated initializers, `std::optional`, `std::string_view`, `constexpr`, `[[nodiscard]]`). **Do not use modules.**
- Use `.contains()` to search associative containers.
- Use `const` wherever possible. If it can be `const`, make it `const`.
- **Never use `const_cast`.** If something needs to be mutable, add a method that explicitly returns a mutable version.
- Return `const` objects unless callers usually need to change their state.
- Prefer function overloading to name variants (`GetAnim(int)` / `GetAnim(const char*)`, not `GetAnimByIndex` / `GetAnimByName`).
- Use brace initialization when possible, and **always** default-initialize variables (`int32_t m_Foo{};`).
- Avoid raw `new`. It is allowed only when reconstructing objects or when absolutely necessary.
- Avoid pointers unless needed. Once a pointer has been null-checked and must not be null, pass a reference.
- **Never assume a pointer is valid.** Null-check it. After the check, later accesses don't need re-checking.
- Watch for TOCTOU issues (for example, entities or components that may be destroyed between a lookup and a use).
- Global variables and free functions that are file-local go in an anonymous namespace. Prefix globals with `g_`.
- **Anonymous namespaces are always at the top of the `.cpp`, directly after the includes.** Never open one between function definitions. Use a single `namespace { ... }` block per file, and add to it if the file already has one.
- Keep headers compact. Prefer forward declarations to includes.

### Types
- **Always** use `<cstdint>` fixed-width integer types (`uint16_t`, `int32_t`, `int64_t`). Never use `unsigned short`, `long`, and similar.
- Use `enum class`, never C-style enums. Give it an explicit underlying type when it matters for serialization.
- Declare a new enum in the header where it's needed (for example, inside the class or namespace that uses it), **not** in `dCommon/dEnums/`. That folder holds existing enums only, which you should keep using.
- Write float literals with the `f` suffix and a digit after the decimal point: `0.5f`, `1.0f`. Never `0.5` or `1.f`.
- **Never use `std::wstring`.** Use `std::u16string` and the conversion helpers in `GeneralUtils.h` (`UTF8ToUTF16`, `UTF16ToWTF8`, `ASCIIToUTF16`).
- Use `GeneralUtils::TryParse<T>()` (returns `std::optional<T>`) for **all** string-to-number parsing.
- Use `GeneralUtils::ToUnderlying()` to convert an enum to its underlying type.
- Object IDs are `LWOOBJID` (`int64_t`). Compare against `LWOOBJID_EMPTY`.
- Never use `RakNet::BitStream::ReadBit`.

### Naming
| Kind | Style | Example |
|---|---|---|
| Functions / methods | PascalCase | `void ThisFunctionDoesSomething();` |
| Local variables / parameters | camelCase | `float maxDistanceFromPlane;` |
| Class member variables | `m_` + PascalCase | `float m_X;` |
| Globals | `g_` + camelCase | `g_someValue` |
| Classes / structs | PascalCase, no prefix | `class Vec3;` |
| Typedefs | camelCase + `_t` | `typedef int fileHandle_t;` |
| `#define`s | UPPER_SNAKE_CASE | `#define SIDE_FRONT 0` |
| Enums | `e` + PascalCase | `enum class eMissionState` |

**Never use snake_case** for identifiers, except in `#define`s.

### Formatting
- **Tabs only**, never spaces for indentation. One tab is four columns wide. Use LF line endings, UTF-8, and a final newline (see `.editorconfig`).
- Opening braces go on the same line everywhere: functions, classes, namespaces, control flow.
- `else` goes on the same line as the closing brace: `} else {`.
- Don't add spaces inside parentheses: `if (x)`, `x = (y * 0.5f);`.
- The `*` and `&` attach to the type: `Entity* entity`, `const std::string& name`.
- **When using `auto` for a pointer, always write `auto*`**: `auto* comp = entity->GetComponent<MissionComponent>();`.
- Use `const auto&` for read-only iteration, and structured bindings for maps: `for (const auto& [id, value] : map)`.
- `const` goes before the type: `const int* p`, never `int const* p`.
- Use early returns for validation: `if (!entity) return;`.
- `case` labels in a `switch` align with the `switch` keyword. Scope a case with `{}` when it declares locals.

```cpp
switch (type) {
case eMissionTaskType::VISIT_PROPERTY:
{
	if (!InAllTargets(value)) break;
	AddProgress(count);
	break;
}
default:
	break;
}
```

### Comments
- Function and class docs use the Doxygen `/** */` style:
  ```cpp
  /**
   * Function description
   * @param param1 Description of param1
   * @return Description of return value
   */
  ```
- Use `//` for inline comments. Keep them short and only explain what the code can't show.

### Classes
Declare members in this order:
1. Constructor/destructor (followed by a blank line)
2. Friend classes
3. Public variables
4. Public methods
5. Protected variables
6. Protected methods
7. Private variables
8. Private methods

Mark methods `const` when they don't modify state. Mark leaf classes `final` where appropriate.

### Headers and Files
- Start every new header with `#pragma once`. Some older headers use `#ifndef` guards, so leave those alone unless you're refactoring the file.
- Group includes in this order, with a blank line between groups:
  1. The matching header (`Vec3.h` in `Vec3.cpp`)
  2. C system headers (`<math.h>`)
  3. C++ standard library headers (`<cstdint>`, `<vector>`)
  4. Third-party headers (`"BitStream.h"`)
  5. Internal headers (`"dCommonVars.h"`)
- Put one class per `.h`/`.cpp` pair, with the file named after the class. Use `.cpp` and `.h` only.

---

## Security: Never Trust the Client

**Assume every game client is malicious.** Anything that arrives over the network (packets, game messages, chat, slash command arguments, property and model data) can be forged.

- Check that every read from a client bitstream succeeded. A `Deserialize` that fails must return `false`, and the message must then be dropped.
- Bounds-check every client-supplied count, length, index, and enum value before using it. Never allocate or loop based on an unchecked client size.
- Check that the sender is allowed to do the action: it owns or controls the object it names, it's in range, it has the item, currency, or mission state it claims, and its GM level is high enough (`requiredGmLevel`, `eGameMasterLevel`).
- The server is authoritative. Never accept a client's word for rewards, loot, currency, stats, positions, or mission progress. Work them out or check them on the server.
- Look up object IDs from the client through `Game::entityManager` and null-check the result. Never assume an ID refers to a valid entity of the expected type.
- Treat client strings as untrusted. Run player-visible text through the chat filter where applicable, and never put client data into SQL except as bound parameters.
- When rejecting bad input, log it with `LOG` (including the player or account) and fail safely. Don't crash, assert, or leave state half-updated.

---

## Logging

Use the `printf`-style macros from `dCommon/Logger.h`:
```cpp
LOG("Player %llu loaded zone %i", playerId, zoneId);
LOG_DEBUG("Verbose detail: %s", info.c_str());
```
Put verbose or diagnostic output under `LOG_DEBUG`. Log meaningful failures with `LOG`.

---

## Global Singletons

These are declared in [dCommon/Game.h](dCommon/Game.h) under the `Game` namespace: `Game::logger`, `Game::server`, `Game::config`, `Game::entityManager`, `Game::zoneManager`, `Game::chatFilter`, `Game::assetManager`, `Game::randomEngine`, `Game::chatSysAddr`. Use them directly. Don't pass them around.

---

## Common Patterns

### Components (`dGame/dComponents/`)
```cpp
class FooComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::FOO;

	FooComponent(Entity* parent, const int32_t componentID);

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

private:
	int32_t m_Value{};
};
```
- Fetch a component with `auto* comp = entity->GetComponent<FooComponent>();` and null-check the result.
- Components are attached in `Entity.cpp` with `AddComponent<T>(componentID)`.
- Register game-message handlers in the constructor: `RegisterMsg(&FooComponent::OnSomeMsg);`.

### Game Messages (`dGame/dGameMessages/`)
- **Legacy:** static `GameMessages::SendXxx(...)` functions that build a bitstream with `CBITSTREAM` / `CMSGHEADER` / `SEND_PACKET`.
- **Preferred for new code:** structs derived from `GameMessages::GameMsg`, which override `Serialize` / `Deserialize` / `Handle` and are sent with `.Send(...)`.
  ```cpp
  GameMessages::GetFlag flagMsg{};
  flagMsg.target = player->GetObjectID();
  flagMsg.flagID = someFlag;
  ```

### Scripts (`dScripts/`)
- The header has `#pragma once` and `#include "CppScripts.h"`, and declares a class deriving from `CppScripts::Script`. Override only the hooks you need (`OnStartup`, `OnPlayerLoaded`, `OnUse`, `OnTimerDone`, `OnFireEventServerSide`, ...).
- The `.cpp` includes its own header first.
- Add the `.cpp` to the directory's `CMakeLists.txt`. Subdirectories use `add_subdirectory` plus a `foreach` that appends prefixed paths.
- Register the script in [dScripts/CppScripts.cpp](dScripts/CppScripts.cpp): `#include "ClassName.h"`, plus a map entry:
  ```cpp
  {"scripts\\path\\L_SCRIPT_NAME.lua", []() { return new ClassName(); } },
  ```

### Game Database (`dDatabase/GameDatabase/`)
- Access it with `Database::Get()->Method(...)`.
- To add a query:
  1. Declare a pure virtual in the right `ITables/IXxx.h` interface.
  2. Implement it in **all three** backends: `MySQL/`, `SQLite/`, and `TestSQL/` (TestSQL is a stub for unit tests).
- Use `std::optional` for lookups that may find nothing, and `std::string_view` for string parameters.

### Migrations (`migrations/`)
- Use `dlu/mysql/` and `dlu/sqlite/` for game DB schema and data. Name files `<N>_<description>.sql`.
- MySQL and SQLite are numbered **independently**, so use the next free number in each folder. A schema change usually needs a migration in **both**.
- `cdserver/` holds CDClient (client data) migrations.

### CDClient Tables (`dDatabase/CDClientDatabase/CDClientTables/`)
```cpp
auto* table = CDClientManager::GetTable<CDFooTable>();
```
Each table is a `CDTable<Derived, Storage>` with a `LoadValuesFromDatabase()` that reads rows through `CDClientDatabase::ExecuteQuery`.

### Slash Commands (`dGame/dUtilities/`)
Register commands in `SlashCommandHandler::Startup()` using designated initializers. Put handler implementations in `SlashCommands/` (`DEVGMCommands`, `GMGreaterThanZeroCommands`, `GMZeroCommands`). Do not forget to update the [documentation](./docs/Commands.md) when adding new commands.
```cpp
Command FooCommand{
	.help = "Short help",
	.info = "Long description",
	.aliases = { "foo" },
	.handle = DEVGMCommands::Foo,
	.requiredLevel = eGameMasterLevel::DEVELOPER
};
RegisterCommand(FooCommand);
```

---

## Contribution Rules

- **Only modify the currently checked-out git branch.** Never create, switch to, commit to, rebase, merge into, reset, delete, or push any other branch (local or remote).
- **Never open a pull request for a change that hasn't been tested in a real game client** (see [Building and Testing](#building-and-testing)).
- Each change should address **one concern** with as few changed lines as possible. Don't mix functional changes with whitespace or style cleanups.
- Don't refactor or "improve" unrelated code while fixing something. Mention it instead.
- Commit messages:
  - Make one conceptual change per commit.
  - Write the subject in the **imperative mood**, so it completes "When applied, this commit will ___" (e.g. `Fix Entity.cpp bug causing infinite loop`).
  - In the body, explain **why** the change was made, not what changed.
- To ignore mass-formatting commits in blame, run `git config blame.ignoreRevsFile .git-blame-ignore-revs`.
