# Guidance provenance and discovery

Reviewed: 2026-12-05. These references support setup mechanics; local user rules
and current source declarations determine project engineering requirements.

- [Codex AGENTS.md discovery](https://learn.chatgpt.com/docs/agent-configuration/agents-md)
  explains startup discovery along root-to-working-directory paths, overrides,
  and instruction size limits. Arbitrary `.codex/*.md` files need explicit reading.
- [Codex configuration](https://learn.chatgpt.com/docs/config-file/config-basic)
  distinguishes trusted project config from personal defaults. No shared model,
  credential, approval-policy, or machine-specific config is imposed here.
- [Local skill discovery](https://learn.chatgpt.com/docs/build-skills)
  documents `.agents/skills/`. This setup uses ordinary referenced guidance;
  it does not pretend that `.codex/skills/` is a universal discovery location.
- [Orthodox reference notes](orthodox-cpp.md) link the upstream style background
  and the pinned code examples that inform the C++ subset.

Verify actual loading in the Rider/Codex integration in use, especially a session
launched from a build directory or a project without Git history. A fresh session
should identify the source-root `AGENTS.md`, shared conventions/maintenance, and
consumer supplements when present. Do not claim changing a Markdown file updates
the model's weights or reloads already-injected instructions in every live client.
Read a changed authoritative guide explicitly during the current conversation.
