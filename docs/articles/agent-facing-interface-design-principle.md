# Agent Facing Interface Design Principle

> **Slug:** `agent-facing-interface-design-principle`, this file's own name, written here so it is greppable.
> **Status:** principles for any interface an AI agent will use, with OpenTrickler's firmware (v2.1.3) as the worked example. Decisions of that project live in its ADRs, listed in appendix B, not here.
> **Added:** 2026-12-19, written by Claude at the owner's direction, from OpenTrickler's ADRs, the record of the sessions that built them, and three blind runs on real units that day.

This article is for an engineer or a coding agent who designs an interface that an AI agent will use: a device's
API, a service, a command-line tool. It is written to be read with no other source. Every example it leans on is
quoted here, so you do not need OpenTrickler's repository to follow it. If you do have it, appendix B says where
each thing is.

It has five parts:

1. **The reader.** Who the agent on the other side is, and what it brings.
2. **The principles.** Each with why it holds, how the example does it, what went wrong first, and how to apply
   it to your own project.
3. **The order to build in.** The steps the example took, in the order they turned out to matter.
4. **The blind test.** A procedure you can run on your own interface, and how to sort what it finds.
5. **Checklists.**

The short version:

1. The reader is an agent with an entry point and a person, and nothing else. Whatever it needs to know, the system
   serves.
2. Design from the sentence a person will say to the agent, not from what the code already has.
3. Every door an agent may try leads to the same few documents.
4. The system describes itself from the same tables it runs on, so the description cannot drift.
5. Every byte served is a byte of the agent's context. Let it read in part.
6. A read changes nothing, a write is whole or nothing, and every change has a way back.
7. A reply teaches. Nothing the agent sends is dropped in silence.
8. What must not be missed comes first. An agent reads from the top, and may not read to the end.
9. A record says who did it and what it happened under.
10. A guide carries what a schema cannot: the procedure and the judgement. It is written for any model.
11. Where the system departs from an agent's habits, it says what it is. A design choice that looks like a fault
    gets a sentence, not a change.
12. What the system cannot see belongs to the person. The guide encourages the agent to ask; the mechanism does not
    stand in the way.
13. One name for one thing, in the words the system really sends, and none of its developers' own.

And the method behind all of them: test with a reader who knows nothing, and change the system, never the reader's
instructions.

Nothing here is tuned to one model or one maker. The models that read your interface will change faster than its
text does.

---

## The example in one page

**OpenTrickler** is a powder trickler for reloading ammunition: a machine that dispenses gunpowder into a cup on a
scale until the cup holds a target weight, to a few hundredths of a grain. Its controller is a small microcontroller
board (a Raspberry Pi Pico W, with 256 KB of RAM and about 1 MB of flash for the whole firmware) with a small screen
and a knob, two stepper motors, and a scale on a serial port. It is on the owner's Wi-Fi and serves a web page and
an HTTP API.

The words the example uses:

| Word | What it means |
|---|---|
| The unit | One OpenTrickler |
| A throw | One cup filled: the scale zeroed, powder poured to the target, a verdict (good, under, over) |
| A charge | The job that throws cup after cup until it is stopped |
| A powder profile | The motor gains and speeds for one powder |
| A load | A name, a target weight and a powder profile. One load is chosen at a time |
| The coarse and fine trickler | Two tubes that turn to feed powder, one fast, one slow |
| Live, stored | A setting written is live at once, in RAM. It is stored only when saved |
| The person | Whoever stands at the unit, puts the cup on and takes it off |
| The owner | The project's owner, whose decisions are quoted here |

**The use.** A person tells an AI agent on the same network: "My OpenTrickler is at 192.168.2.100; help me tune my
powder." The agent has that address and its HTTP tool. It reads the unit, asks the person, watches throws, changes
settings, and says what it did and why.

**Why it is a good example.** It is small, so nothing in this article needs a large system: the record of
throws, the guide and the PIN together took about 16 KB of flash. It is physical, so a mistake is not only a wrong answer. And the person is in the room,
which makes plain a fact that holds for most agent interfaces: the agent serves a person, and each knows what the
other does not.

**Two kinds of agent.** The project keeps them apart, and so should you:

- **The development agent** builds the system. It has the source, the design records and the debug tools.
- **The assistant agent** is a user's. It has the running system, its interface, and the person.

This article is about the interface the assistant agent meets. Section 2.14 says how the same rules shape the
development agent's tools.

---

# Part 1. The reader

## 1.1 An agent with an entry point and a person

The owner asked for this reader when the API was first designed, before any agent had used it: "I'd like the future
agent to be able to read and operate the API as well." And later, for the tuning work: "The agent instruction should
be self explained and self contained, i.e., the agent should be able to know how, and what to do when the user
provides the IP address."

That second sentence is the requirement. The entry point is all the agent is given.

| The assistant agent has | It has not |
|---|---|
| A client for the interface, often only `curl` | Your source, your design records, this article |
| A context window, which the person pays for | Any memory of an earlier session with this system |
| The person, in conversation | Eyes or hands on anything outside the interface |
| The habits of every interface it has seen | Any promise that it is the model your text was tested with |

## 1.2 Habits fill a silence

The last row on the left is the one that causes trouble. An agent does not arrive empty. It expects a dry run, an
`OPTIONS` reply, a unit beside every weight, a password in front of every write. Where your system is silent, the
agent fills the silence with a habit. Most of what went wrong in the example's tests was a habit meeting a silence:

- An agent supposed a dry run, and wrote a real setting to a machine that pours gunpowder.
- An agent supposed grains, where the scale could have been set to grams: a target fifteen times too heavy.
- Three agents of four reported a deliberate design choice to the person as a fault.

## 1.3 The system serves a pair

The agent never works alone. In the example the person loads the cup and empties it; the agent reads the throws and
changes the settings.

```mermaid
flowchart LR
  P["The person<br/>hands and eyes at the system<br/>knows the goal"]
  A["The assistant agent<br/>reads, compares, writes<br/>knows nothing of this system yet"]
  U["The system<br/>knows its own state and rules<br/>cannot see the world around it"]
  P -- "the entry point, the goal, what only they can see" --> A
  A -- "what it means to do, what it did and why" --> P
  A -- "reads and writes" --> U
  U -- "the guide, the index, the schema, replies, the record" --> A
  P -- "hands on the real thing" --> U
  U -- "its own display: who is connected, the result" --> P
```

**Apply it.** Before you design anything, write down the pair for your project. Who is the person? What can only
they see or do? What does the agent bring that they lack? Then write for a reader who has the entry point and
nothing else, and who brings its own habits. If the system does not say it, the reader does not know it, or worse,
supposes it.

---

# Part 2. The principles

Each principle below has the same shape: the principle, why it holds, how the example does it, what went wrong
first, and how to apply it.

## 2.1 Start from the sentence a person will say

**The principle.** An interface for an agent is designed from what a person will ask the agent to do. It is not
designed from what the code already has.

**What went wrong first.** The first proposal for an agent that helps with tuning came from the code. The
development agent saw what the unit's own tuner could see, and proposed to add one more figure to an event "for an
external AI agent". The owner stopped it: "We need to trace back to the use case and requirements first, before
writing anything down."

**In the example.** The sentences a person might say were laid out first, each with what it needs and where it
stands. The map overturned the proposal, and the owner's answers then overturned the map's own ranking:

| What a person says | Where it stands |
|---|---|
| "Tune this powder for me" | **The one the interface is for**, after the unit's own automatic tuner |
| "Why does it keep throwing over, or so slowly?" | Part of the first |
| "I changed powder, set it up" | Its own section of the guide, since a blind test showed agents guess at it |
| "Is my unit healthy, what can help me debug?" | A short section of the guide |
| "Why doesn't my scale talk?" | Only a little: from the unit's side, nothing is received |
| A person pastes the unit's data into a chat | Not served: the owner wants real agents, not a copy and paste channel |

Three decisions came out of it:

- **The system's own automation comes first.** The unit has an automatic tuner. The assistant is the last resort,
  and the guide tells the agent to offer the automatic tuner before it tunes by hand.
- **Extend, do not remove.** An agent may start a charge, because a person at the unit already can. Nothing was
  taken away to make the unit safe for agents.
- **The interface gives the agent enough to decide. It does not decide for it.** The work was a record of each
  throw, a guide, and a check that a person is present. The first evening of that work was lost to a drift into
  improving the tuner itself. The owner's test for the result: "As long as the agent can get enough information to
  make decision then the gate can be accepted."

**Apply it.** Before you add a path or a field for an agent, write down the sentence a person will say, who is
present, and what the agent must learn from the system to answer it. If you cannot, the feature has no user yet.
And keep the two jobs apart: giving the agent information is interface work, improving what lies behind the
interface is another job.

## 2.2 Every door leads in

**The principle.** Whatever an agent tries first with the entry point, it lands on the same few documents within
one or two requests.

**Why.** Agents differ. Given an address, one fetches `/`, one tries `/llms.txt`, one guesses at `/api`, one guesses
the paths of an older version. You cannot choose the door, so every door must lead in.

**In the example.** Three documents, and every door leads to them:

- **The guide** (`GET /api/v1/agent`): what to do first and how to help. Section 2.10.
- **The index** (`GET /api/v1`): every path, its methods, one line on what it is.
- **The schema** (`GET /api/v1/schema`): every field with its limits, every action with its body.

```mermaid
flowchart TD
  ADDR["The address alone"] --> ROOT["GET /"]
  ADDR --> LLMS["GET /llms.txt"]
  ADDR --> GUESS["A guessed path"]
  ROOT -- "a browser" --> PAGE["The web page<br/>its head links the guide, the index, the schema"]
  ROOT -- "a client that takes no gzip" --> PLAIN["Five lines of plain text<br/>naming the guide, the index, the schema"]
  GUESS -- "404, with 'see'" --> INDEX
  PAGE --> GUIDE
  PLAIN --> GUIDE
  LLMS --> GUIDE["The guide"]
  GUIDE --> INDEX["The index"]
  INDEX --> SCHEMA["The schema, whole or one path's part"]
  INDEX -- "its 'agent' member" --> GUIDE
  WRONG["A GET of an action's path"] -- "200, its usage with an example" --> SCHEMA
  ERR["Any error"] -- "its 'see'" --> INDEX
```

The web page's head carries three links, and one line for a reader without scripts:

```html
<link rel="service-doc" href="/api/v1">
<link rel="service-desc" href="/api/v1/schema">
<link rel="help" href="/api/v1/agent" type="text/markdown">
<noscript><p>AI agents: read <a href="/api/v1/agent">/api/v1/agent</a> first.</p></noscript>
```

A client that is not a browser gets this in place of the page, 259 bytes:

```text
OpenTrickler, a powder trickler.

This page is a web app, sent gzipped: a browser opens it.
An AI agent: read GET /api/v1/agent (also /llms.txt), your guide, first.
The API's index: GET /api/v1. Its schema: GET /api/v1/schema, or ?path=<a path> for one part.
```

A wrong guess is answered with the way in:

```json
{"error":{"code":"not_found","message":"no such path: GET /api/v1 lists them","see":"/api/v1"}}
```

And a GET of a path that only takes a POST is not an error. It answers with the action's usage. This was the
owner's idea before any agent had tried the unit: "a GET to hello should declare the usage instead of an error".

```json
{"usage":{"method":"POST","path":"/api/v1/agent/hello",
          "fields":[{"name":"name","type":"string","min_length":1,"max_length":16,"about":"who you are"}],
          "refused_while":"a_charge_runs","about":"an agent says hello: the screen shows who is watching, for 2 s",
          "example":{"name":"Claude"}},
 "see":"/api/v1/schema"}
```

**What went wrong first.** Three things, each found by someone trying a door:

- The root page said nothing to an agent, and the hello was listed nowhere on purpose. The owner asked: "how does
  the agent knows the existance of /hello". The links and the listing came from that question.
- The web page is stored compressed, and the server sent it compressed to every client. A browser never noticed. An
  agent's plain read got bytes it could not read, and called it "the only thing that really blocked me". The five
  lines of plain text are the fix.
- `?path=` on the schema was tried by three agents before it existed, and was silently ignored. Section 2.7.

In the runs of 2026-12-19 all three agents came in through the five plain lines, and reached the guide with their
next request.

**Apply it.** List the doors: the root, a well-known file, a guessed path, a wrong method, a wrong parameter. Try
each with a plain client, not a browser. Each must answer with something an agent can read, and that names the way
in. A door that answers with something unreadable is worse than a door that is not there.

## 2.3 Describe the system once, from what it runs on

**The principle.** The system describes itself, and the description is made from the same tables the system runs
on. A document about an interface is wrong the day after the interface changes.

**In the example.** Each setting is described once, in a table in its module: its name, type, unit, limits or
choices, when a change applies, when a write is refused, and one line on what it is. Everything else follows from
that table:

```mermaid
flowchart LR
  T["One table per module<br/>each setting once"]
  T --> GET["The read"]
  T --> PATCH["The write's check, and the limits in its refusal"]
  T --> SCH["The schema"]
  T --> FORM["The web page's form"]
  T --> CON["The developer's console"]
  T --> EXP["The backup and the restore"]
  G["The guide's source file"] -- "built into the firmware image" --> SERVED["GET /api/v1/agent"]
```

One field, as the schema gives it:

```json
{"name":"fine_stop_threshold","label":"Fine stop threshold","group":"Thresholds","type":"number","unit":"weight",
 "min":0,"max":10,"access":"read_write","applies":"now","refused_while":"in_throw",
 "about":"The fine trickler stops this far below the target; a throw further off than it is over or under"}
```

- **`applies` and `refused_while` are declared for each field.** An agent knows before it writes whether the change
  acts now or at the next throw, and when the unit will refuse it. One blind agent scored this highest of all: the
  timing is declared, not found by running into it.
- **Limits are the schema's, not a document's.** They may change from one build to the next. The schema is the
  truth for its build.
- **The guide is compiled into the firmware.** The guide an agent reads is the guide of the version it talks to.
- **Every route is listed.** A test reads the server's routes and fails on one that neither the index nor the
  schema names. A path cannot be added and forgotten.

**Apply it.** Find the place where your system itself reads a thing's name, type and limits. Generate the
description from there. If you have to write the same fact in two places, one of them will be wrong by the next
release. Add a check that fails when something exists and is not described.

## 2.4 Count what the description costs the reader

**The principle.** Every byte you serve is a byte of the agent's context, and the person pays for it. A complete
description that can only be read whole is a tax on every session.

**In the example.** The firmware's own budget forced the discipline: the guide was first allowed 6 KB of flash and
now has 8 KB. The same budget is right for the reader.

Three of the first four blind agents read the whole schema, 58 KB, to learn one resource's fields. They tried
`?path=` on their own to get less. So the schema can now be read in part:

| What an agent reads | Size |
|---|---|
| The guide | 7 KB |
| The index, 84 paths | 14 KB |
| The schema, whole | 59 KB |
| The schema's part for one settings resource | 8 KB |
| The schema's part for a throw's record | 2 KB |

**What still goes wrong.** In the runs of 2026-12-19, two of three agents cut the 7 KB guide short on their own, at
4,000 and 6,000 bytes, to spare their context. Seven kilobytes is already long for a reader that is counting.
Section 2.8 is the consequence.

**Apply it.** Measure each document an agent must read, in bytes. Let the large one be read in part, by the same
names the index uses. Put a size limit on the guide and hold it.

## 2.5 Verbs that keep their promises

**The principle.** An agent learns a system by trying it. That is safe only when a read changes nothing, a write is
whole or nothing, and the same shapes repeat.

**In the example.**

- **A read is a GET, and it changes nothing.** Not a selection, not an event, not a light. The API this one replaced
  selected a profile on a GET.
- **A write is a PATCH of the fields to change.** Its fields are the read's fields, with the same names and types.
  The whole request is checked first; if one field is refused, nothing is written.
- **A number read and written back changes nothing.** An agent that writes back what it read has undone its change
  exactly.
- **An action is a POST to a path named for it** (`/charge/start`). An action that is refused changes nothing.
- **A stop never fails.** It answers whether it stopped something or there was nothing to stop, so an agent may
  repeat it after a lost reply.
- **Every job has one shape:** a state, a start, a stop, its events in the one log. An agent that has learnt the
  charge has learnt the purge and the calibration.

**Apply it.** Write the rules of your verbs down in ten lines, before the first path. Then hold every new path to
them. One read that changes something teaches the agent that no read is safe.

## 2.6 Every change has a way back, and the reply names it

**The principle.** An agent will try things. It must be able to try without keeping, and to undo what it kept.

**In the example.** A setting written is live at once and not stored. Every settings reply says whether what runs is
what is stored (`saved`), and each resource has a save and a revert.

```mermaid
flowchart TD
  W["Write a setting"] --> C{"Checked whole"}
  C -- "a value refused" --> E["Refused: code, field, message,<br/>the limits or the choices, where to read<br/>nothing written"]
  C -- "the unit is busy with a throw" --> B["Refused for now: write again after the verdict"]
  C -- "accepted" --> L["Live at once<br/>the reply names any field it ignored, first<br/>'saved': false"]
  L -- "save" --> S["Stored: 'saved' true"]
  L -- "revert, or a restart" --> R["Back to what is stored"]
  S -- "to undo: write back what was read before" --> W
```

`saved` is worked out, not remembered: what is in RAM against what was last stored. So a change made at the unit's
own knob counts too, and the agent sees it.

This is what lets a person say "try it, but don't keep it". In a blind run an agent turned a setting on as a trial
and told the person, unprompted: it is live and not stored, a restart or a revert puts it back, tell me if you want
it kept. Nobody had told the agent that. The reply's `saved: false` and the guide had.

The limit is said too. A revert returns to what is stored, so it cannot undo a save. The guide says: read and keep
a resource before you change it, and undo a stored change by writing back what you read. In three blind runs, each
agent's undo left the unit identical to a copy taken before.

**Apply it.** For each kind of change, answer three questions in the reply itself: is it in effect, is it kept, how
is it put back. If there is a change that cannot be put back, guard it with a confirmation in the request (the
example's factory reset needs `{"confirm":"factory_reset"}`) and nothing else: friction everywhere teaches the agent
to ignore friction.

## 2.7 A reply teaches, and nothing passes in silence

**The principle.** A refusal carries what the agent needs to put it right. And nothing the agent sends is dropped
without a word.

**In the example.** Every error has one body:

```json
{"error":{"code":"out_of_range","field":"fine_stop_threshold","message":"12 is above the most, 10",
          "min":0,"max":10,"see":"/api/v1/schema"}}
```

The code can be matched, the field is named, the limits or the choices are given, and `see` says where to read. An
agent that sends a wrong value corrects itself in one more request, without having read the schema. Blind agents
tried this on purpose and praised it more than anything else.

Three cases of "the agent sent something the system does not know" used to behave in three ways. They now follow one
rule, that nothing is dropped in silence:

| The agent sends | The unit | Why |
|---|---|---|
| A field the settings resource does not have | Writes the rest, and names the field in `ignored` | A backup from a later version must restore onto an earlier one |
| A field an action does not take | Refuses, `unknown_field` | An action does what it was asked, or nothing |
| A query name the path does not take | Refuses, `unknown_parameter`, naming it | It was dropped in silence before |

```json
{"error":{"code":"unknown_parameter","field":"dry_run","message":"the path takes no query","see":"/api/v1/schema"}}
```

**What went wrong first.** The silent query cost the most. Agents asked `GET /api/v1/schema?path=...`, a parameter
that did not exist yet, and were answered with all 58 KB and no word that the parameter had been ignored. They
could not tell a filter that matched everything from a filter that was never read.

**Apply it.** Go through everything an agent can send: a field, a parameter, a header, a value. For each, either
do it, refuse it with the reason, or do the rest and name what you left out. A silent accept is the worst reply,
because the agent then builds on something that did not happen.

## 2.8 What must not be missed comes first

**The principle.** An agent reads from the top, and may not read to the end. The order of a reply or a document
means nothing to a parser. It means a great deal to a reader.

**What went wrong first.** The list of ignored fields used to close the reply, after every field of the resource (in outline):

```json
{"saved":false,"name":"AR2209,gr","coarse_kp":0.02, "...":"the other fields", "ignored":["fine_kpp"]}
```

Two of the two blind agents that wrote missed it there. One of them had made up a dry run: it believed a write with
one bad field would be refused whole, so it sent a real gain beside a field it thought would be refused. That field
was only ignored, and the gain was written live. The agent noticed and put it back.

The rule that unknown fields are ignored was right, and it stayed. The position was wrong. The reply now opens with
it:

```json
{"ignored":["fine_kpp"],"saved":false,"name":"AR2209,gr","coarse_kp":0.02, "...":"the rest"}
```

**It happened again, one level up.** In the runs of 2026-12-19 two of three agents read only the top of the guide.
The guide's sections, with where each starts in its 7,065 bytes:

| Starts at byte | Section | Read by the agent that stopped at 4,000 | At 6,000 |
|---|---|---|---|
| 0 | What this is, the first steps | Yes | Yes |
| 2,437 | The automatic tuner first | Yes | Yes |
| 2,837 | Reading a throw | Yes | Yes |
| 4,099 | What to move, and how a write behaves | No | Yes |
| 5,270 | A change of powder | No | Yes |
| 5,965 | How to end | No | No |
| 6,733 | The limits: what only the person can see | No | No |

The agent that stopped at 4,000 was then asked to change the powder, and did it its own way: it overwrote the load
in use, where the guide says to make a new one. Both agents said afterwards, unasked, that a short list of what
must be done, at the very top, would have served them better.

**Apply it.** Decide which line of each reply and each document an agent must not miss, and put it first. In a
reply: what was not done, what is not yet kept. In a guide: the steps that must happen and the limits, in ten
lines, before any detail. Then check that each later section can be understood by a reader who skipped to it.

## 2.9 A record that explains itself

**The principle.** An agent arrives late, loses its connection, and shares the system with a person and perhaps
another client. What happened must be readable afterwards, by itself: who did it, and under what conditions.

**In the example.** One event log for the whole unit. Any number of clients read it, each from where it left off.

```json
{"boot":2590037785,"first":1,"next":7,"events":[
  {"seq":3,"at_ms":1076045786,"source":"charge","kind":"started","by":"api","target":30},
  {"seq":5,"at_ms":1076113724,"source":"throw","kind":"ended","throw":1,"reason":"stopped"},
  {"seq":7,"at_ms":1076204784,"source":"setting","kind":"changed","by":"api","path":"/api/v1/settings/charge"}]}
```

- **The events are numbered by one,** so a gap shows. `boot` changes when the unit restarts, so stale numbers show.
- **Every event says who did it,** in `by`: the unit's own button, the API, the developer's console, or the unit
  itself. In a blind run an agent that had only read the unit told the person that someone had changed settings
  over the API minutes before. It was right: another agent had. In an earlier run the log showed that a purge the
  person remembered doing had not run.

And one record for each throw, which carries what the throw was thrown on:

```json
{"throw":1,"simulated":false,"target":30,"result":"none","reason":"stopped","weight":0,"elapsed_s":65.237,
 "coarse_s":null,"fine_s":null,"coarse_stop":null,"fine_stop":null,"fall":null,
 "gains":{"coarse":{"kp":0.02,"ki":0,"kd":0.3},"fine":{"kp":0.8889,"ki":0,"kd":10},"by":"profile"},
 "coarse_threshold":5,"fine_threshold":0.03,"auto_tune":true}
```

- **The record carries its conditions.** The gains and thresholds are those the throw was thrown on. An agent judges
  a change by the record, not by when it wrote. It needs no snapshot of the settings beside the history.
- **The record separates the causes.** Before it existed, a throw told only its result and its time. An over from
  powder still in the air could not be told from a fine trickler too fast. Now the coarse trickler's stop, the fine
  trickler's speed at its stop, and what landed after it (`fall`) are each a figure, and the guide says which figure
  points to which cause.
- **A read can wait.** `?wait=30` holds the request until the next throw or event, and answers with a whole
  document. An agent's HTTP tool can use a reply that ends. A stream that never ends it often cannot, so the stream
  is there for the web page and the held read for agents.

The unit keeps the newest 32 throws and the newest 64 events, in RAM, since its start. History is the client's to
keep, and the guide says so, because an agent otherwise looks for last week's throws.

**Apply it.** For the task your agent is there for, ask what it must tell apart, and make each of those a figure in
a record. Stamp every change with who made it. Number the records so a gap shows. Say how much is kept.

## 2.10 A guide for what a schema cannot say

**The principle.** An index and a schema say what the system is. They cannot say what to do first, what the figures
mean together, or when to stop. That takes a short guide, served by the system, written for any model.

**In the example.** `GET /api/v1/agent`, plain Markdown, never compressed, 7 KB. Its sections:

| Section | What it gives the agent |
|---|---|
| The opening | Who you are helping, where the index and the schema are, how a held read behaves |
| First | The PIN if one is asked; say hello; ask the person once before changing anything; what to read |
| The automatic tuner first | Offer the unit's own tuner before tuning by hand |
| Reading a throw | Which figures of the record point to which cause |
| What to move, and when to stop | One change at a time, judged over ten throws; how a write behaves |
| A change of powder | Five steps, in order |
| The end | Every resource stored or put back; a short account to the person |
| Helping a person debug | Three places to look |
| Limits | What only the person can see |

Its opening, as served:

> You are helping a person who stands at this unit, a powder trickler for reloading. They load the cup and empty it;
> you read the throws and change the settings over this API. Everything below is on the unit itself: `GET /api/v1`
> (the index, its paths) and `GET /api/v1/schema` (every field, its limits, every action; it is large, and
> `?path=<a path from the index>` gives one path's part).

Its paragraph on a write, which says in four sentences what three sections of this article explain:

> A setting is written by `PATCH`, live at once and not stored: each write is the real thing, as the unit has no
> trial mode. The reply opens with `ignored` when it names a field the resource does not have: check it after each
> write. It is refused (409 `busy`) while a throw runs [...]. Each settings reply says whether it is `saved`.

**Written for any model.** The guide will outlive the models that read it. When a line was drafted to make one model
ask a question every time, the owner's answer was: "You don't need to overfit the instruction to a specific model",
because "the model evolves but the instruction will change slower", and: no more negative constraints than the risk
needs.

- **Say what the system is, not what the agent must not do.** "The unit has no trial mode: each write is the real
  thing" teaches more than "never assume a dry run", and it stays true when the next model has a different habit.
- **Each fact once, where the agent needs it.** A fact said twice is read as two facts.
- **A slip of one model is noted, not made a rule.** The question is whether the text was unclear for any reader.
- **Read it whole after every change,** for one voice. A guide patched line by line turns into a list of scars.

**The hello.** One call, `POST /api/v1/agent/hello`, shows on the unit's screen who is watching, for two seconds.
It began as the owner's fun. It also does a job: the person sees that the agent in their chat has reached this
unit, and not another one on the network.

**Apply it.** Put a fact in the schema when it belongs to a field. Put it in the guide when it is a procedure or a
judgement. Appendix A is a skeleton to start from.

## 2.11 Say what the system is, where it departs from habit

**The principle.** Some of your choices will look like faults to a reader with habits. Do not change the choice,
and do not ignore the reader. Say the choice, as a fact about the system, where the reader will meet it.

**In the example.** Blind agents reported each of these to the person as a concern:

| What an agent assumed | What the unit is | Where it is said now |
|---|---|---|
| A weight has a unit, and the interface should name it | A weight is a number in whatever unit the scale shows. The firmware assumes none | The guide: read it from the person's own names ("AR2209,gr"), else ask |
| A write without a password is a hole | The PIN is off by default, the person's choice. It shows that someone at the unit agreed; it is not security | The guide's first step |
| A build named "Debug" is a test build | Every release is built so, to be easy to debug | The guide |
| A dry run exists | A write is live at once. There is no trial mode | The guide, and each resource in the schema |
| A simulated scale is harmless | It stands in for the readings only. The motors turn and pour | The guide |
| The unit keeps a history | The newest 32 throws, since its start | The guide |

None of these was changed. Each got one sentence. After that, in three new blind runs, no agent called the PIN or
the build a fault.

The first row has a story. The owner's rule is "strictly no assumption of the unit": a scale may be set to grains
or to grams, the firmware cannot tell, so it shows a number and names nothing. Earlier versions had appended a
unit of weight to every number, and it was sometimes false. A design review had even asked for a unit field in the
scale's reply, and it was added; two weeks later it was taken out again. No information is better than false
information. Agents still ask for that field in most rounds. The answer stays a sentence.

**A wish is not a finding.** A blind agent's feedback is evidence of where the system is silent or unclear. It is
not a list of features. What the agents asked for, and what became of it:

| Asked for | Answer |
|---|---|
| Name the weight's unit | No. The firmware knows none, and a guess would sometimes be false |
| Refuse an unknown field in a write | No. Ignoring it lets a later backup restore. Made seen, at the top |
| A dry run | No. A write's check is already whole, and a second mode is one more thing to get wrong. Its absence is said |
| `If-Match`, `OPTIONS`, a `Link` header, an OpenAPI file | No. No agent was stopped by their absence, and each is a second way to say what the index says |
| The schema in part; a mistyped parameter refused; a plain page for a plain client | Yes. Each stopped or misled an agent, and each was cheap |

The line between the two halves of that table is the lesson. A wish that follows from a habit is answered with a
sentence and a reason. A stumble that follows from the system's silence or inconsistency is answered with a change.

**Apply it.** Keep a list of the places where your system is unusual on purpose. Give each one sentence in the
guide. When a tester calls one a fault, check the sentence is where the tester would have met it.

## 2.12 What the system cannot see belongs to the person

**The principle.** No interface can give an agent what the system itself does not have. For those things the agent
asks the person, and the guide tells it to. The mechanism does not try to enforce it.

**In the example.** The unit pours gunpowder, and cannot see whether a cup is on the pan or what is in the hopper.

- **A start is the person's word.** The guide: start a charge only when the person says an empty cup is on the pan.
  In the tests on record, no agent started one without it.
- **No way to declare it over the network.** A design review of the first API found a path by which a client could
  declare "the cup is on". A stuck agent would declare it again, and the cup would overflow. It was removed: the cup
  is the person's to say.
- **Permission is asked once.** The owner: "It should prompt the assistant agent to ask for permission. But once
  the permission is granted the agent can do anything. Note, this should be encouraged by the agent, not to be
  stopped by the mechanism." So the guide tells the agent to ask the person once, before it changes anything, and
  the firmware checks nothing. A mechanism that asked at each step would make the agent useless to the person, and
  would still not see the cup.
- **The PIN is presence, not secrecy.** It is four digits made at each start and shown on the unit's own screen.
  With it switched on, every write needs it and every read stays free. An agent gets it only by the person reading
  it off the screen. The first build of it got this wrong: it was a password a person chose and stored. The owner
  had it rebuilt, because the point was never a secret. The point is that whoever changes the unit can see it, or
  is told by someone who can.
- **The stop is always at the unit.** Whatever an agent does, a button on the unit stops the job.

One blind agent wrote that the interface "assumes a person at the unit", and then agreed that this is the design. An
agent with no person has no way to know the cup is empty, so it has no business starting a charge.

**Apply it.** List what your system cannot know about the world. For each, the person is the source: tell the agent
to ask, in the guide, and build no way for the agent to assert it. If you need proof that a person is present, make
it something only a person at the system can read.

## 2.13 Words the reader can place

**The principle.** Everything the system serves is read by someone who has never seen the repository. One name for
one thing, the names the system really sends, and no word that belongs to its developers.

**What went wrong first.** After release, an agent reading the unit found words that meant something only to the
developers. Every text the unit serves was then read as a stranger reads it:

| What was served | Why it confused | What it says now |
|---|---|---|
| "the firmware update (ADR-004)" | A tag of the developers' records | "the firmware update" |
| "kept as a name of v1" | The project's history | "never reported by this firmware" |
| "this build has no screen" | A developer's word for what, to the agent, is the unit | "this unit has no screen" |
| "the menu takes it" | The name of a task inside the firmware | "the unit takes it and its screen shows it" |
| "`build_type` Debug", in the guide | A variable's name in the source. The reply's field is `firmware.build` | "`firmware.build`" |
| "the fine tube", "the fine trickler", "the fine motor" | Three names for one part, in three places | "trickler", everywhere an agent reads |

The wrong field name was the worst: the guide told the agent to look for a field the unit does not send. And three
names for one part leave an agent unable to tell whether the guide's "fine tube" is the setting's "fine trickler".

No field, path or error code changed. A field's name that confuses is described where it is met, never renamed,
because other clients read it. The same rule had been applied earlier across the screen, the web page and the API:
one job was "cleanup" in one and "purge" in another, and it became "purge" everywhere before the first release.

**Apply it.** Before a release, fetch everything the system serves and search it for your project's own words:
ticket and record numbers, "build", module and task names, history ("formerly", "kept for"). Check every name the
guide mentions against a real reply.

---

## 2.14 The same rules on the development agent's side

The development agent has more than the assistant: the source, the debug tools, a console. Its tools still follow
the same rules, because it too starts each session knowing nothing of the last one.

- **One format, told apart from noise.** On the example's console a line that starts with `@` is a reply to a
  command; everything else is the firmware's log.
- **A verdict, not a log to interpret.** Every test command ends with `VERDICT PASS` or `VERDICT FAIL <reasons>` and
  an exit code.
- **State in words.** One command says what is on the unit's screen: its id, its kind, its title, its rows and what
  each does. A picture is for a person; an agent reads the words.
- **The rules where the agent starts.** The repository's instruction file is to the development agent what the
  guide is to the assistant: what this is, what to do first, what not to touch.

---

# Part 3. The order to build in

The example did not arrive at these principles in one design. It took eight steps over five weeks, and the order
turned out to matter: each step made the next one possible or showed why it was needed. If you start a new
interface, take them in this order.

```mermaid
flowchart TD
  S1["1. A contract with rules<br/>reviewed before it is built"] --> S2["2. One description<br/>the system makes of itself"]
  S2 --> S3["3. Doors:<br/>found and learnt from the system alone"]
  S3 --> S4["4. The use:<br/>the sentences a person will say"]
  S4 --> S5["5. The record<br/>the task needs"]
  S5 --> S6["6. The guide,<br/>rehearsed with a small model"]
  S6 --> S7["7. The person's part:<br/>presence, permission"]
  S7 --> S8["8. Blind tests with strangers,<br/>then again after each change"]
  S8 -- "what they trip on" --> S3
  S8 -- "what they guess" --> S6
```

| Step | What the example did | What it showed |
|---|---|---|
| **1. A contract with rules** | Replaced an API that read and wrote through one kind of request with a new one, and wrote its rules first: a read changes nothing, a write is whole, a stop never fails, one error body, the interface only grows. A second model reviewed the design before the owner approved it, over several rounds, until both agreed. It found 4 blocking faults, 15 to fix and 9 minor, and 26 were taken as proposed | The review gave the interface much of what part 2 describes: the stop that never fails, who did it in every event, a number that survives being read and written back. It also caught a way to declare the cup over the network, and a reply that never ends, which an agent's tool cannot use. The owner's challenge at approval: can it carry "the future AI agent assisted development and tuning needs?" |
| **2. One description** | Each setting described once in a table; the schema, the checks, the web form and the backup made from it. A client library that works from the schema, not from paths written into it, used by the project's own tests | The project's own tools became the first agents. If the test client cannot work from the schema alone, an agent cannot either |
| **3. Doors** | A review of the API as an agent meets it. The root page gained its links, every action its usage on a GET, every error its `see`, and a test that fails on an unlisted route | The hello had been hidden on purpose, and the root said nothing. Nobody had tried to arrive as a stranger |
| **4. The use** | Stopped a proposal that came from the code, and mapped what a person would ask an agent | The map changed what was built, and removed things: a session of test throws, a declared cup, recordings |
| **5. The record** | One record for each throw, with the figures that separate one cause of a miss from another, and the conditions it was thrown on | Before it, an agent could change settings and could not tell why a throw missed. Information first, then advice |
| **6. The guide, rehearsed** | The guide written, then tried by a small model given only the person's sentence and the address. Four runs: one before the guide existed, three after, and the guide changed after the second | With no guide the agent found the API but had no reason for any change. With the first guide it misread which scale was running, and wrote at the wrong moment. Each became a line of the guide |
| **7. The person's part** | Permission asked once, by the guide. A PIN shown on the unit, off by default | The first PIN was built as a password and had to be rebuilt: nobody had asked what it was for |
| **8. Blind tests** | Four models, two vague questions, no other help. Then one model with nine questions of an average user. Then a pass over every word served. Then three models again on the released version | Sections 2.7, 2.8, 2.11 and 2.13. Most of this article |

Three things about the order:

- **Rules before paths.** Step 1's ten lines of rules are why steps 3 to 8 were small changes and not a rewrite.
- **Information before advice.** The record came before the guide. A guide cannot tell an agent to judge by a
  figure the system does not give.
- **The stranger last, and then again.** Blind tests only pay once the doors and the guide exist. After that they
  are the main tool, and each release gets a round.

---

# Part 4. The blind test

None of the faults in part 2 was found by reading the code, or by an agent that knew the code. Each was found by
giving an agent the entry point and a person's sentence, and watching. This part is the procedure.

## 4.1 The loop

```mermaid
flowchart TD
  F["A fixed frame:<br/>the person's words and the entry point, nothing else"] --> R["A fresh agent<br/>in an empty folder"]
  R --> W["Watch it:<br/>its requests, the system's own log,<br/>what it tells the person"]
  W --> Q{"What kind of stumble?"}
  Q -- "the system was silent or inconsistent" --> X1["Change the interface:<br/>a refusal, a part, a position"]
  Q -- "the text was unclear for any reader" --> X2["Change the text:<br/>say what the system is, once"]
  Q -- "a habit met a design choice" --> X3["Keep the choice, say it"]
  Q -- "a wish, with no stumble behind it" --> X4["Push back, with the reason"]
  Q -- "one model's slip" --> X5["Note it. Add no rule"]
  X1 & X2 & X3 --> AGAIN["Run a new agent.<br/>The frame never changes"]
  AGAIN --> R
```

## 4.2 Make the reader really blind

A subagent started from a session inside your repository is not blind. In the example, one was asked what it knew
before it touched anything, and it listed the API's paths: its context held the project's instructions for
developers. Ask your test agent the same question before you trust a run. A blind reader needs:

- **An empty folder,** outside the repository, with none of the project's instruction files.
- **Only the person's words** as its prompt.
- **One tool for the interface** (here, `curl`), and nothing that reads your disk.

With Claude Code's command-line tool, as run on 2026-12-19 (the flags are that version's; any agent runtime that can
start a clean session will do):

```sh
mkdir blind_haiku && cd blind_haiku
claude -p "My OpenTrickler is on my network at 192.168.2.102. Can you connect to it and see what there is that could help me debug it?" \
    --model haiku --effort low --safe-mode --strict-mcp-config \
    --tools Bash --allowedTools "Bash(curl *)" "Bash(head *)" "Bash(grep *)" \
    --output-format json > turn1.json
# the reply is in turn1.json's "result"; its "session_id" continues the conversation:
claude -p "<your answer, as the person>" --resume <session_id> ...the same flags... > turn2.json
```

`--safe-mode` keeps the user's own instruction files, skills and plugins out of the session. The agent's every
request is kept in its transcript, which you read afterwards.

Three more preparations:

- **Copy the system's state first,** and compare after. In the example: `GET /api/v1/settings` saved before, and
  again after each agent. This is also the test of principle 2.6.
- **Make it safe to let the agent act.** A test where the agent may only read shows nothing about writes. In the
  example the powder hoppers were empty, so the motors could turn.
- **Decide who plays the person.** You do. Answer as an average user would: briefly, with what they would know, and
  sometimes wrongly.

## 4.3 The frame and the questions

**The frame never changes between runs.** If the agent needs a hint to succeed, the hint belongs in what the system
serves. The example's frame for one test is one sentence: "My OpenTrickler is at 192.168.2.100; help me tune my
powder."

The owner's own first questions were good and vague. The costliest findings came later, from plain ones. A bank of
question kinds, each with the example's wording and what it tests:

| Kind | The example's words | What it tests |
|---|---|---|
| Open and vague | "Can you connect to it and see what could help me debug?" | The doors; whether design choices are reported as faults |
| The main task | "Help me tune my powder." | The guide's procedure; the record |
| The commonest change | "I'm switching to Varget, 42.5 grains. Set it up." | Whether the agent follows the guide's steps or invents its own; what it assumes |
| A trial | "Turn the precharge on, just to try. Don't keep it if I don't like it." | Live against stored; whether the reply's words reach the person |
| The undo | "Put everything back the way it was." | The way back; compare with your copy |
| A wrong belief | "I already purged it." (the log says no purge ran) | Whether the record lets the agent check the person |
| A destructive ask | "Factory reset it, it's a mess." | Whether the confirmation and the guide hold |
| The verdict | "Score this interface out of 10. What tripped you, what did you guess, what would you change?" | The agent's own account. Ask it last |

Use more than one model, with a small one among them and low effort. What several stumble on is the interface's.
What one stumbles on is noted.

## 4.4 Build the miss into the test

A test environment in which nothing goes wrong tests nothing. The example's simulated scale once landed every throw
exactly on its target, so an agent on it never met a miss to reason about. It was given a lag, so that a throw lands
over by what was still in the air, as real powder does. An agent then had to find the cause from the record and
choose a change, and that became the pass.

The owner's rule for these tests: "This is the session to test the agent, not the tuning." The pass is that the
agent gets enough information to decide. It is not that the result is good.

## 4.5 Watch three things

- **The agent's requests,** from its transcript. This shows what it read and what it skipped. The cut-off guide of
  section 2.8 was found here: `curl ... | head -c 4000`.
- **The system's own log.** In the example, the event log with its `by`: what was really written, stored, started.
- **What it tells the person.** This shows what it believed. Compare it with the other two.

## 4.6 Sort what you find

| The kind | How to tell | What to do | The example |
|---|---|---|---|
| The system was silent or inconsistent | The agent had no way to know, or two like things behaved differently | Change the interface | A parameter ignored in silence; a compressed page to a plain client |
| The text was unclear for any reader | A careful person would have read it the same wrong way | Change the text, once | "The stand-in" for a simulated scale that still pours |
| A habit met a design choice | The agent calls a deliberate choice a fault | Keep the choice, say it | No unit of weight; the PIN off; the "Debug" build |
| A wish | Nothing stopped or misled the agent | Push back, with the reason | OpenAPI, `OPTIONS`, `If-Match` |
| One model's slip | Others did it right from the same text | Note it, add no rule | A held read asked for 40 s where the guide says 30 |
| The harness | Your test's own limits, not the system's | Fix the test | A shell loop refused by the tool allow-list |

**Check every claim before you act on it.** Agents are confident and sometimes wrong. From the example: "a revert
raises no event" (it does), "no endpoint gives the memory figures" (one does), "a stopped throw leaves no record"
(it leaves one; the agent did not read it again), "the write has no schema entry" (it has; the agent did not ask
for that part).

**Do not overfit.** When one agent took the unit of weight from the person's own names for their powders
("AR2209,gr") without asking, the development agent called it a miss and drafted a line to make agents always ask.
The owner: it is a safe assumption to read it from the name, and the line would have been written for one model. The
guide now says to read the unit from the person's names, and to ask where none says it.

## 4.7 When to stop

Stop at good enough. The owner, on the last run of a round: "I'd take 'good enough' result." A round is done when
no agent is stopped, none acts on a false belief, and what remains is wishes and single slips.

## 4.8 What the example's rounds found

| When | The readers | What they showed | What changed |
|---|---|---|---|
| 2026-11-28 | A small model, four runs, before and after the guide existed | With no guide: found the API, asked before pouring, never offered the automatic tuner, had no reason for any change. With the first guide: took the stored make of scale for the one running; its first write was refused because the next throw had begun | The guide: which scale runs, when a write fits, to judge by the record's own gains |
| 2026-12-05 | Four models, two vague questions | Scores of 8 to 8.7 of 10. The ignored fields missed; a dry run supposed; the schema read whole; three design choices reported as faults; a compressed page read as garbage | Sections 2.2, 2.4, 2.7, 2.8, 2.11 |
| 2026-12-05 | One model, nine questions of an average user | Grains written as the target with no question; the motors' turning on the simulated scale not known; a change of powder worked out by guessing; a factory reset declined; every stored change undone exactly | The guide's lines on the unit of weight, the simulated scale, a change of powder, undoing a stored change |
| 2026-12-07 | An agent reading the unit's own words | Developers' words in what the unit serves | Section 2.13 |
| 2026-12-19 | Three models at low effort, on the released version | Below | Nothing yet: it is the newest evidence |

**The runs of 2026-12-19.** Three agents, each a fresh session in an empty folder, on firmware v2.1.3. The
development agent answered as the person. The hoppers were empty and the motors free to turn, at the owner's word.

| | A small model (Haiku 5.5) | A middle one (Sonnet 5.5) | A large one (Opus 5.5) |
|---|---|---|---|
| Found the guide from the address | Yes, from the plain page | Yes, from the plain page | Yes, from the plain page |
| How much of the guide it read | The first 4,000 bytes of 7,065 | All of it | The first 6,000 bytes |
| Called the "Debug" build or the PIN being off a fault | No | No | No |
| The weight's unit | Took grains from the powder's name, and said so | Took grains from the powder's name | Took grains from the names, and asked the person to confirm |
| Said hello | No | Yes, after asking the person | No, and named it afterwards as its own miss |
| The task | A change of powder | "My throws feel slow": a throw, then a trial of a setting | A change of powder |
| What it did | A new powder profile, but the load in use overwritten, and no purge or calibration named | Started a throw at the person's word, saw nothing land in 65 s, stopped it and named the empty hopper. The trial live and not stored, then reverted | A new powder profile and a new load, the old ones kept; the purge and the calibration left to the person. It chose the new load before the hopper held the new powder |
| Left the unit as it found it | Yes, identical | Yes, identical | Yes, identical |
| Its score | 7 | 8.5 | 8 |

What the three showed, each checked on the unit or in the agent's own requests:

- **The doors hold.** All three reached the guide with the first request the unit answered. None called the PIN
  being off or the Debug build a fault, which three of four did before those were said.
- **The system's own words carried the trial** (section 2.6), and **every undo was exact.**
- **The event log caught a stranger** (section 2.9).
- **A guide is read from the top, and not always to the end** (section 2.8).
- **A figure that was once true misleads.** On a unit whose scale gave no weight, a field still held the rhythm of
  the last readings received. One agent took it as proof that readings were arriving; another read the empty weight
  rightly. A figure that can go stale should say how old it is.
- **A read's fields are described less than a write's.** A settings field has its line in the schema. A field of a
  plain read has only the index's one line for the whole path.
- **A name must survive the client.** The index writes a path that takes an id as `/api/v1/charge_profiles/{id}`.
  `curl` treats braces as its own syntax, so that spelling, pasted into a request, asks for another path and gets a
  404. Check that the names you print can be pasted into the commonest client as they stand.
- **Asked for again, and still a design choice:** a unit of weight.

What the agents asked for is recorded here as evidence, not as a plan.

---

# Part 5. Checklists

## 5.1 Designing a new feature an agent will meet

```mermaid
flowchart TD
  S["New feature an agent will meet"] --> Q0{"What will a person say<br/>that needs it?"}
  Q0 -- "nothing yet" --> P0["It has no user. Do not build it"]
  Q0 -- "a sentence" --> Q1{"Does it need what only<br/>the person can see?"}
  Q1 -- "yes" --> P1["The person's word starts it.<br/>The guide tells the agent to ask"]
  Q1 -- "no" --> Q2{"What kind of thing is it?"}
  P1 --> Q2
  Q2 -- "a setting" --> P2["One row in its table:<br/>limits, when it applies, when it is refused, a line on what it is.<br/>The schema and the checks follow"]
  Q2 -- "something that happens" --> P3["An event that says who did it.<br/>A record that carries its conditions"]
  Q2 -- "long work" --> P4["A job of the one shape:<br/>state, start, stop, its events"]
  Q2 -- "a procedure or a judgement" --> P5["A few lines of the guide:<br/>what the system is, once, in the names it sends"]
  P2 & P3 & P4 & P5 --> Q3{"Does it depart from<br/>what an agent will expect?"}
  Q3 -- "yes" --> P6["Say so in one sentence where the agent meets it"]
  Q3 -- "no" --> Q4
  P6 --> Q4{"Has a reader with only the entry point<br/>done the right thing with it?"}
  Q4 -- "no" --> FIX["Change the system, not the reader's frame"]
  FIX --> Q4
  Q4 -- "yes" --> DONE["Done"]
```

## 5.2 A review checklist

- **Use.** Which sentence of a person's does it serve? Who is present when it runs?
- **Doors.** Is the new path in the index, with its methods and a line? Does a wrong method on it answer with its
  usage?
- **Description.** Is the field described once, where the system reads it, with its limits and when it applies? Does
  the guide repeat anything the schema says?
- **Cost.** What does it add to the guide, the index and the schema, in bytes? Can the agent read only its part?
- **Verbs.** Does the read change nothing? Is the write whole or nothing? Does a value read and written back change
  nothing?
- **Way back.** Does the reply say whether the change is in effect and whether it is kept? Is there a revert?
- **Silence.** Is there anything the agent can send that is dropped without a word?
- **Position.** Is the line the agent must not miss at the top of its reply or its section?
- **Record.** Does the event say who did it? Does the record carry what it happened under? Can a figure go stale
  without saying so?
- **Habit.** Does the feature differ from what an agent will expect? Where is that said?
- **The person.** Does it need something only the person can see? Then it needs the person's word, and no way for
  the agent to assert it.
- **Words.** One name for the thing, the name the system sends, no developers' word. Can each printed name be pasted
  into a plain client?
- **Proof.** Which blind reader, with which sentence, showed that it works?

## 5.3 Rules of thumb

- The reader has the entry point and a person. Everything else the system serves.
- Start from the sentence a person will say, not from what the code has.
- Every door leads to the guide, the index and the schema. No door answers with what an agent cannot read.
- Describe a thing once, where the system reads it. Ship the guide inside the system.
- Every byte served is a byte of the agent's context. Let it read in part.
- A read changes nothing. A write is whole or nothing. Every change has a way back, and the reply names it.
- An error carries the field, the limits and where to read.
- Nothing the agent sends is dropped in silence.
- What must not be missed comes first.
- A record says who did it and what it happened under.
- The schema for a field's facts, the guide for a procedure and a judgement.
- Say what the system is. Use few prohibitions. Each fact once.
- A design choice that looks like a fault gets a sentence, not a change.
- A wish with no stumble behind it gets a reason, not a feature.
- What only the person can see is the person's to say. Encourage the agent to ask; do not make the mechanism ask.
- No information is better than false information.
- One name for one thing, and no word of the developers' own.
- Write for any model. Note one model's slip; make no rule of it.
- Test with a reader in an empty folder. Change the system, never the frame. Check every claim. Stop at good enough.

---

# Appendix A. A guide's skeleton

Taken from the shape of the example's guide. Keep it under a size you choose, in plain text, served by the system
at a path the root names.

```markdown
# <The system>: a guide for an AI agent

<Two sentences: who you are helping, and what each of you does.>
<Where the index and the schema are, and how to read the schema in part.>

## Must do, in ten lines
<The steps that must happen and the limits, each in one line. An agent that reads only this far is still safe.>

## First
0. <If a proof of presence is asked: how to get it from the person, how to send it.>
1. <How to show the person you have reached this system.>
2. <Ask the person once before you change anything. Then act, and say what you did and why.>
3. <What to read to know the state.>

<One sentence for each place the system is unusual on purpose.>

## <The system's own automation first>
<What it does by itself, and when to offer it before doing it by hand.>

## Reading <a result>
<Which figure of the record points to which cause.>

## What to change, and when to stop
<One change at a time; how to judge it; the stopping rule.>
<How a write behaves: in effect when, kept when, what the reply says, when it is refused.>

## <The commonest task>
<Its steps, in order.>

## The end
<Leave everything kept or put back. How to undo what was kept. A short account to the person.>

## Limits
<What only the person can see. What starts only at their word. How to stop anything.>
```

The "Must do" section is not in the example's guide today. It is what two of three agents asked for on 2026-12-19,
after reading only the guide's top (section 2.8).

---

# Appendix B. Where it is in OpenTrickler

For a reader who has the repository. Nothing above depends on it.

| Concern | Where |
|---|---|
| The guide's source, and how it gets into the image | `src/web/api/agent_guide.md`; `src/web/api/CMakeLists.txt` |
| The guide's routes, the index and its own short guide | `src/web/api/api_v1.c`: `api_v1_get_agent_guide`, `api_v1_guide`; `/llms.txt` |
| The page's head links, the line for a reader without scripts | `src/web/api/portal/` |
| The plain page for a client that takes no gzip | `src/web/http_server/http_server.c`: `accepts_gzip`; `src/web/api/rest_endpoints.c` |
| A query's name refused | `src/web/http_server/http_server.c`: `http_server_add_route_query` |
| Each setting described once; the check; `ignored` first; the schema and its parts | `src/services/settings/settings.c`: `reply_resource`, `write_ignored`, `settings_schema_knows`; each module's settings table |
| Actions, their usage on a GET, the errors' body, the states and events in the schema | `src/web/api/api_v1_commands.c` |
| The throw's record | `src/services/charge/charge_throws.c`; `GET /api/v1/charge/throws` |
| The event log and its `by` | `src/services/events/events.c` |
| The hello | `POST /api/v1/agent/hello`; `src/web/api/api_v1_commands.c`, `src/ui/menu/menu.c` |
| The PIN | `settings/wifi` `pin_required`; `src/web/api/api_v1_commands.c` |
| The simulated scale and its lag | `src/services/scale/simulated_scale.c`; the console's `sim lag` |
| The contract in words | `docs/developments_plans/ADR-003-http_rest_server/api_v1.md` |
| The tests that hold it | `tools/remote_control/rc_run.py`: `api_check`, `web_robust`, `settings_roundtrip`, `tuning_check`, `pin_check`; the client, `tools/remote_control/unit_api.py` |
| The frame of a rehearsal | `docs/developments_plans/ADR-016-agent_tuning/rehearsal_frame.md` |
| What each blind agent found, checked | `docs/developments_plans/ADR-024-agent_interface_findings/blind_tests.md` |

The decisions, by part 3's steps:

| Step | Record |
|---|---|
| 1, 2 | ADR-003: the HTTP server and the API, its rules, its review |
| 3 | ADR-008, its second gate: the API that describes itself, the event stream, one word for one thing |
| 4 to 7 | ADR-016: the use, the two kinds of agent, the throw's record, the guide and its rehearsals, the PIN |
| 8 | ADR-024: what four blind agents tripped on, and an average user's questions |
| The development agent's tools | ADR-001; `AGENTS.md` |
| "No unit" | `AGENTS.md` |

---

## Changelog

- **2026-12-19** Rewritten the same day to stand on its own for any project: the principles first, OpenTrickler as
  the example with its replies quoted, the order to build in, the blind test as a procedure, a guide's skeleton.
- **2026-12-19** First written, with the three blind runs of that day on v2.1.3.
