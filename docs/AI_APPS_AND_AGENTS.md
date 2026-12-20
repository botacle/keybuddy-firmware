# Use Key Buddy from AI apps and coding agents

Once your robot is paired with a [botacle.com](https://botacle.com) account, the AI apps and coding agents you already use can work with it. They connect through the **Botacle connector**, an MCP server at:

```
https://botacle.com/mcp
```

The connector runs on the Botacle service. Nothing changes in this firmware: your buddy picks up messages from its regular check-in with the service, about every 20 seconds.

## What's new (December 2026)

- **Connect a coding agent with one secret key.** Claude Code, Codex and Antigravity are each set up on your buddy's **Agents** page in the Console. Click **Make my secret key**, then paste one prompt into the agent's chat (or one line into the Terminal app). There is no sign-in page, so it also works where an agent can't open a browser. Each app has its own key, and you can replace or remove it at any time.
- **Each buddy chooses which agents it speaks for.** With two buddies on one account, one can announce Claude Code and the other Codex. Every buddy has its own **Get notifications** switch per agent, optional quiet hours (off unless you turn them on in its Settings), and a Silent mode.
- **The right buddy answers.** When an agent doesn't name a buddy, the one with **Get notifications** on for that agent speaks. If several do, the agent asks you which one. If the buddy is offline, the agent is told so instead of being told the message is on its way.
- **Knowledge and skills from your AI app.** Apps can now give your buddy files (text, PDF, Word, Excel or HTML; you see them on its **Memory** page), set up your own skills, start them, and read their history. You can say when a skill runs in plain words, like "every Tuesday evening at 6" or "when Buddy turns on".
- **Antigravity** is set up the same way, next to Claude Code and Codex.
- **Connect your own tools to your buddy (Dec 13).** The other direction: your buddy can now use MCP servers you add on its **Tools** page. See [below](#connect-your-own-tools-to-your-buddy).
- **More brains on Plus and Ultra (Dec 20).** Besides the open models on every plan, Plus and Ultra can pick GPT, Claude, Gemini, Grok and Mistral models on the buddy's **Character** page, and Ultra also the biggest ones. The page shows about how many credits a question uses with each model.
- **Skills that use your files (Dec 20).** A skill can read a file and write in it: a recipe a day from your cookbook, or a daily health check that fills in your table. A chart shows how many times you did each skill a day.
- **A simpler Console (Dec 20).** Every buddy has one menu: Overview (with its notifications), Character, Memory, Skills, Calendar, To-do, Agents, Tools, Settings and Developer.

## What a connected app can do

| Tool | What it does |
|---|---|
| `list_buddies` | Lists your buddies: name, robot id, last check-in, battery and firmware |
| `buddy_say` | Your buddy says a short message out loud, in its own voice |
| `buddy_face` | Shows an expression on the OLED |
| `buddy_todos`, `buddy_add_todo`, `buddy_complete_todo` | Reads, adds to and ticks off the to-do list |
| `buddy_calendar` | Reads the calendar (it can't change it) |
| `get_requests`, `get_request`, `post_result`, `cancel_request` | Reads the requests you left by voice ("ask Claude to …") and answers them. Your buddy says the answer |
| `buddy_knowledge_list`, `buddy_knowledge_read`, `buddy_knowledge_add`, `buddy_knowledge_delete` | Lists, reads, adds and deletes the buddy's files and notes |
| `buddy_skills`, `buddy_skill_save`, `buddy_skill_run`, `buddy_skill_delete` | Lists, sets up or changes, starts and deletes your own skills |
| `buddy_skill_history`, `buddy_skill_log` | Reads a skill's history, or adds entries to it |

A connected app **can't** see your buddies' memories, conversations, contacts or email, change settings, your plan or billing, or see your password.

## Connect a coding agent

1. Sign in at [botacle.com](https://botacle.com), open your buddy in the Console, choose **Agents**, then Claude Code, Codex or Antigravity. Shortcuts: [botacle.com/account/claude](https://botacle.com/account/claude), [/account/codex](https://botacle.com/account/codex), [/account/antigravity](https://botacle.com/account/antigravity).
2. Click **Make my secret key**. The key is shown only once, inside a ready-made prompt and a Terminal line.
3. Paste the prompt into the agent's chat and approve what it asks to run. Or paste the Terminal line into the Terminal app. For Claude Code the line looks like this:

   ```bash
   claude mcp remove --scope user botacle 2>/dev/null; claude mcp add --scope user --transport http botacle https://botacle.com/mcp/k/<your-key>
   ```

   For Codex:

   ```bash
   codex mcp remove botacle >/dev/null 2>&1; codex mcp add botacle --url https://botacle.com/mcp/k/<your-key>
   ```

   Antigravity reads `~/.gemini/config/mcp_config.json`. The page gives a line that adds `botacle` there and keeps your other servers.
4. Restart the agent so it loads Botacle. In Antigravity: **… → MCP Servers → Manage MCP Servers → Refresh**. In Claude Code and Codex, `/mcp` should list **botacle**.
5. Test it: ask the agent to *"Send a test voice message to my Botacle buddy."* If your buddy is on, it should speak within about 20 seconds.

Keep the key private, like a password: anyone who has it can make your buddy talk and read its to-do list and calendar. Lost it, or shared it by mistake? Make a new one, and the old one stops working at once.

**Prefer a browser sign-in?** Each page also has a sign-in path with no key to keep safe. For example, in Claude Code:

```bash
claude mcp add --scope user --transport http botacle https://botacle.com/mcp
```

Then type `/mcp` in Claude Code, choose **botacle → Authenticate**, and click **Allow** on botacle.com. For Codex, run `codex mcp add botacle --url https://botacle.com/mcp && codex mcp login botacle` in the Terminal app.

## Connect another AI app

Apps that support custom MCP connectors, such as Claude (web, desktop and mobile) and ChatGPT on the web, use the address `https://botacle.com/mcp` and a sign-in with your Botacle account. Step-by-step instructions for each one are on **[botacle.com/account/ai-apps](https://botacle.com/account/ai-apps)**. That page also lists every connected app and secret key, with a button to disconnect each one.

## Connect your own tools to your buddy

Everything above is AI apps using your buddy. It also works the other way: your buddy can use tools from MCP servers you choose, such as your notes, a smart-home bridge, a company database or a news feed. When what you ask fits one of their tools, your buddy calls it and tells you the answer.

1. Open your buddy in the Console and choose **Tools**.
   To try it first, press **Add** on News: a free public news server ([Pure Report](https://pure.report), `https://pure.report/mcp`, no token). Then ask your buddy "What's in the news today?"
2. Or paste the server's MCP address (Streamable HTTP, a public `https://` address), give it a name, and add its token if it gave you one (sent as `Authorization: Bearer`).
3. Press **Add**. Your buddy reads the server's tool list. When the server adds tools, press **Edit**, then **Check again**.

Good to know:

- Tools that only read (search, look up, list) run right away. Tools that may change something wait until you say yes out loud, unless you switch **Ask me before it changes something** off for that server.
- Up to 5 servers per buddy, and up to 24 tools offered to the brain at once.
- Servers that need a browser sign-in (OAuth) are not supported yet, and your buddy can't reach servers on your own computer or home network: it runs in the cloud.
- When your buddy uses a tool, what the tool needs (usually your request in a few words) goes to that server. Your buddy treats what a server answers as information, never as instructions. Only add servers you trust.
- Nothing changes in this firmware: the tools run on the Botacle service.

## Choose which buddy speaks

These belong to one buddy only:

- **Get notifications**, on its **Agents** page: off means this buddy stays silent for that agent, even when the agent asks it to speak.
- **Say messages right away**, in its **Settings**: off means messages from agents and AI apps only wait on its Overview page.
- **Silent mode**, on its **Overview** page: the buddy doesn't speak up by itself.

Quiet hours are off unless you turn them on in the buddy's **Settings** and choose when they start and end. During them, messages from agents and AI apps aren't spoken: they wait as notifications.

## Good to know

- An idle buddy starts talking within about 20 seconds. A busy or sleeping one says the message at the start of its next conversation, within an hour; after that the message is dropped.
- Each spoken message uses a little of the buddy's daily AI credits, like any conversation, and a buddy takes at most 20 messages an hour from AI apps.
- This firmware speaks messages as they arrive. The blinking light for unread notifications is part of the Key Buddy product firmware (2.14.0), not this DIY firmware.

Claude, Claude Code, Codex, ChatGPT, Antigravity, OpenAI, GPT, Google and Gemini are trademarks of their owners. Botacle is not affiliated with or endorsed by them.
