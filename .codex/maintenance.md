# Maintaining guidance during conversations

Applies in the engine and in every consumer project. This is the shared update
protocol, including when the current conversation starts inside Ritual.

## Required correction workflow

When the user gives an explicit durable correction or preference during an
authorized implementation task, update its authoritative document in that same
task. Do not require a second "remember this" request or repeated confirmation.

1. Apply the correction immediately to the current work.
2. Decide its scope using the routing table below. Shared engine requirements
   also govern game code and game implementations of engine-style systems.
3. Find the existing rule/contract and update it in place. Assign a stable ID to
   a new rule. Keep examples short and make applicability explicit.
4. Remove or supersede conflicting text. Record a significant changed decision
   in `decisions.md`, with the reason and the user's actual direction.
5. Extend a relevant mechanical check when reliable enforcement is practical.
   Do not claim a prose rule is mechanically enforced when it is not.
6. Validate references and affected checks. Briefly tell the user which shared
   or local file was updated; do not print the entire guide after every change.

| Conversation content | Authoritative destination |
|---|---|
| C++ style, naming, enum conventions, CMake rules | Engine `.codex/conventions.md` |
| General way Codex should work or capture corrections | Engine `.codex/maintenance.md` |
| Shared ECS/plugin/asset/render/editor invariant | Relevant engine `.codex/contracts/*.md` |
| Engine directory/API boundary | Engine `.codex/architecture.md` |
| General architectural decision or reversal | Engine `.codex/decisions.md`, plus the active contract |
| Engine commands or recurring verified failure | Engine build guide or pitfalls |
| Ritual-only gameplay/content/authoring addition | Relevant Ritual supplement |
| A game-only implementation map or command | Ritual architecture or build guide |
| Work remaining in an ongoing task | That repository's active plan |
| Temporary machine or permission issue | Task report; document a reusable remedy only if verified |

An instruction discussed in a game chat is not automatically game-only. Put it
in the engine guidance if it applies generally. If scope is genuinely ambiguous,
use the narrowest justified scope and ask only when the answer changes the work.

## Planning, exceptions, and conflicts

- "No changes yet", read-only review, or planning-only requests forbid writing
  guidance too. Describe the intended update in the response instead.
- A one-task exception does not replace a durable rule. Do not turn an inferred
  preference, prototype choice, or assistant proposal into user-approved policy.
- A user-directed permanent change replaces the active rule. Keep the old
  decision only as clearly superseded history, not another active instruction.
- Existing code is evidence of implementation, not authorization to contradict
  the user. In particular, Ritual's current C++ style is awaiting review.
- If an authoritative file is unavailable or unwritable, report that the update
  is still pending. Do not claim a correction was saved or silently create a
  conflicting local copy. Continue other authorized work where possible.
- Repository guidance cannot override system/developer instructions, sandbox
  restrictions, or the user's current directions. It cannot grant publishing,
  destructive-operation, or cross-repository permissions by itself.

## Keep the guidance useful

Store active rules once. Consumer files link to the engine and state only local
additions. Do not grow a transcript, grievance list, or speculative `memory.md`.
Distinguish current contracts, historical decisions, implementation debt, and
future plans. Link to normal project documentation instead of copying it.

Update guidance when changing the behavior it describes. Verify file paths and
commands against source. Delete obsolete remedies and mark superseded decisions.
Keep plan reports/evidence in build directories; keep only lasting facts here.
Never include tokens, passwords, private asset contents, or user-machine paths.

## Baselines and checks

The baseline is an inventory of pre-existing violations, not an exemption list
for future work. Do not increase counts or refresh it to make a check pass.
Fix new violations; retain the baseline while unrelated old debt is untouched.
After an authorized cleanup, remove resolved entries without grandfathering
new ones. Adding a deliberate exception requires an explicit user decision.

Verify checker changes with temporary positive/negative fixtures under build.
Do not retain these fixtures or a test suite in source. Never create tests merely
to repeat prose or assert incidental formatting.

## Repository and client setup

Use the real source root for instruction discovery and the configured build
directory for artifacts. Check both root `AGENTS.md` files when crossing repos.
Resolve the engine via the active `FROST_DIR` and verify its identity; the normal
sibling checkout is `../frostfall`. Resolve relative guide links from the file
containing the link, not the terminal's current working directory.

Keep these files versioned. Git actions must preserve unrelated work. A request
to maintain guidance is not permission to commit or push every local change.
Do not change global Git trust, user identity, approval policy, or model defaults
just to make the setup convenient.

## Placement corrections

Persist namespace depth, shared-plugin boundaries, and temporary-only test policy
in engine conventions/contracts so all consumers inherit them. Persist a game's
specific source layout in that game's conventions and architecture map. File or
symbol relocation does not approve rewriting the legacy baseline: transfer only
proven existing occurrences, prune removed debt, and reject new violations.
