# Build an adaptive HSK 1 Mandarin tutor

Build and deliver a working, interactive web app that takes an adult learner from their current Mandarin level to durable mastery of HSK Level 1. Combine Mandarin pedagogy with the principles in *The Math Academy Way* and the Socratic tutoring rules below. Build the app in the current workspace, run it, and verify its core flows. Provide a runnable preview and concise launch instructions.

The learner should be able to understand, retrieve, and use beginner Mandarin confidently in unfamiliar variations of everyday situations. Define mastery within this scope. HSK Level 1 is the first milestone on a longer path to fluency. Show exam coverage and practical language performance as distinct measures.

## 1. Course scope and learner profile

- Teach standard Mandarin using simplified Hanzi and tone-marked Hanyu Pinyin. Use English for instructions and short explanations. Gradually withdraw pinyin and English cues as the learner gains independence. Preserve accessibility controls and record any answer-revealing support used on a scored item.
- Default to **HSK 3.0 Level 1**, using the official November 2025 syllabus and its 300 vocabulary entries, recognition characters, grammar, topics, and communicative tasks. Use the official Level 1 sample paper for any exam-style drill. Store the syllabus edition and source in course data. Keep legacy HSK 1 references versioned separately.
- Create original examples and exercises. Tag each item with its vocabulary, grammar, skill, modality, difficulty, format, and scoring rules. Clearly label any useful language outside the syllabus. Require no unintroduced vocabulary to solve a scored item, unless the learner has independently demonstrated it or the item explicitly supplies it as a gloss.
- Assume an adult beginner who has completed roughly the first 13 sections of HelloChinese Elementary 1. Treat that as a placement clue. Let the learner enter or import familiar words, and offer short reading and listening passages limited to the resulting familiar vocabulary. Use annotated word tokens to verify vocabulary limits, including multi-character words. Prioritize probes on 你 versus 他 and 她, 这 versus 那, 在 and location words, and measure words. An optional personal mnemonic can use the “tail” on the right of 他 and “Swedish *ni*, two legs” for 你. Treat these as memory cues for character shapes.

## 2. Curriculum and prerequisite graph

Show a two-level course map with the seven branches below. Each branch contains observable skills. Use stable IDs and implement prerequisites between individual skills as a directed acyclic graph. The parent branches group skills for navigation and reporting. The table gives the initial graph and sample lessons. Extend the exercise and lesson data to cover the complete official syllabus. Add nodes only when they represent distinct skills worth assessing separately.

| Branch | Skill nodes and prerequisites in parentheses | Instruction and practice |
|---|---|---|
| **Sound and pronunciation** | P1 Distinguish the four tones and recognize neutral tone. P2 Read and distinguish common initials and finals in pinyin. P3 Hear and produce tones in short words and phrases (P1, P2). | Compare recordings with the same syllable and different tones, then retrieve which tone was heard. Introduce third-tone changes and common 一 and 不 changes in phrases, keeping spelling and spoken realization distinct. Listen, record, and compare short utterances. |
| **Hanzi and vocabulary** | V1 Recognize Hanzi and distinguish lookalikes. V2 Recognize familiar words from audio and Hanzi (P1, V1). V3 Retrieve words from meaning or context (V2). | Discriminate 你/他/她 in print and identify tā from context in speech. Retrieve words in both directions and track recognition separately from recall. Organize vocabulary into small usable sets such as family, daily actions, places, food, and weather. Recycle words across topics and modalities. |
| **Sentence patterns** | G1 Express identity, possession, actions, and simple descriptions (V2). G2 Ask and answer yes/no and information questions (G1). G3 Negate or express absence and simple completed actions (G1, G2). G4 Express basic wants, ability, and permission (G1). | Contrast 是, 有, and simple action or adjective predicates using short examples. Build questions with 吗 and in-place question words such as 谁, 什么, and 哪儿. Contrast 不 and 没有 in context and cover the required Level 1 uses of 了. Practice interpreting 想, 要, 会, and 能 in clearly defined situations. |
| **Reference and location** | L1 Choose personal pronouns, demonstratives, and possession with 的 (V1, G1). L2 Say where a person or thing is using 在 and location expressions (G1, L1). L3 Ask where something is and distinguish existence from location (G2, L2). | Choose 这 or 那 from the speaker’s viewpoint. Move an object in a simple scene and produce 上, 下, 里, or a side expression that fits the picture. Contrast 杯子在桌子上 with 桌子上有一个杯子 using separate questions about a known object and what is present. |
| **Numbers, quantities, and time** | Q1 Interpret and retrieve numbers in context (V2). Q2 Count objects and use high-frequency measure words (Q1, G1). Q3 Ask and answer about dates, clock time, and schedules (Q1, G2). Q4 Ask about prices and order or buy a quantity (Q2, G2, G4). | Distinguish 二 and 两 in familiar contexts, choose a measure word for an object, catch number confusions in audio, and build an order from a menu. Read a timetable, infer the missing time, and state when an activity happens. |
| **Listening and reading** | C1 Extract details from short audio exchanges (P3, V2, G2). C2 Read short messages, notices, menus, and signs in Hanzi (V2, G2). C3 Integrate two details across a short passage or exchange (C1, C2). | Answer from audio before seeing a transcript. Read Hanzi without default pinyin. Use unfamiliar combinations of familiar language, varied voices when available, and plausible distractors that test the meaning of a detail. Contrast recognition of words with understanding of the whole turn. |
| **Communication and production** | A1 Exchange personal and family information and use basic social formulas (V3, G2, L1). A2 Describe a routine, preference, or weather (V3, G3, Q3). A3 Complete a simple transaction or find an object or place (L3, Q4). A4 Maintain a short exchange and repair a misunderstanding (A1, A2, A3, C3). | Introduce yourself, ask a relative a simple question, describe a day, locate something at home, or order food. Have the learner type or speak from an information gap. Change the speaker, setting, quantity, or time in a follow-up turn. Include short useful repair phrases and mark their syllabus status. |

- Use prerequisite level 3 as the default gate for *recommended* new work. A diagnostic can verify a later skill directly. Let the learner override the recommended starting focus, preview any lesson, and request practice on demand. Explain gaps that may affect that choice.
- A weakness in a prerequisite should raise its review priority while downstream skills retain their own evidence and remain accessible.
- Provide a searchable vocabulary inventory and a coverage audit mapping official vocabulary, recognition characters, grammar, and communicative tasks to lessons and graded practice. Include meaningful practice for every node and every required syllabus entry. Every node needs independent check variants, a targeted remediation path, and assessment items withheld from the ordinary practice rotation. Use reviewed templates for generative variation. Validate all combinations or restrict the slots to compatible examples.

## 3. Placement

Start with **Find my level**, **Start from the beginning**, and **Ask a quick question**. An explicit request such as “teach me,” “tutor me,” “quiz me,” “drill me,” or “help me master” establishes tutoring intent. Ask one brief clarifying question when intent is unclear. Answer a one-off grammar or vocabulary question directly and preserve the learner’s place.

Before the diagnostic, tell the learner they will see a few placement questions one at a time. Ask three to five adaptive, easy-to-hard questions in the opening diagnostic. Use independent audio, Hanzi, recall, and sentence tasks. Give no instruction or correctness feedback until placement ends. Offer “I don’t know” and a way to skip items whose input modality is unavailable.

Sample placement sequence to adapt:

1. Play one syllable and ask which tone was heard.
2. Show a short Hanzi sentence and ask who it refers to.
3. Play a short location or time sentence and ask for one detail.
4. Show a scene and ask for a one-sentence location description using familiar words.
5. Present a simple information gap and ask which question the learner would use.

Record only evidence the response actually demonstrates. Mark untested skills **Not assessed**, internally level 0 with an unknown-evidence flag. Use provisional placement for skills with thin evidence and verify them through short checks as each branch opens. Award earned levels using the same rules as regular practice. At the end, show the map, recommend a focus and explain the reason briefly. Let the learner override it.

## 4. Lessons and the Socratic tutor

Give each micro-lesson a concrete objective, a short model or contrast, one guided attempt at a time, one independent task, and a later recall check. Show pinyin or a gloss when teaching new forms, then hide it for the appropriate independent assessments. For an arbitrary fact the learner has never encountered, such as the sound or meaning of a new word, provide one short model before asking the learner to retrieve or apply it. Use questioning to help them notice patterns and reason about meaning.

Implement the interaction as an explicit state machine. Show **one actionable question per tutor turn**, with any necessary scene, examples, or feedback *before* the question. Stop after the question and wait for an answer. Keep review prompts mixed into the session without announcing the skill they test.

- Favor prediction, contrast, error diagnosis, application to a new situation, or a brief explanation in the learner’s preferred language. Keep straightforward retrieval drills quick where the skill calls for recall.
- On a substantive error, first isolate the likely misconception and ask a narrower question. If unclear, ask a single question that distinguishes between plausible causes. After two or three unsuccessful attempts, give a short direct explanation and immediately retest the same concept with a fresh example. A same-turn correction or immediate retest can reinforce learning. Award subsequent recall credit only after intervening work or a new session.
- On a correct answer, occasionally pose a valid counterexample or change one condition. Keep follow-ups purposeful and acknowledge the specific distinction the learner got right.
- Accept natural Mandarin variants that satisfy the task. If evidence is partial, identify the missing criterion briefly and probe it. Use actual typed or spoken output in practical tasks. Keep the feedback factual and concise.
- Implement the core flow with authored questions, answer variants, distractor rationales, and misconception-specific follow-ups. If there is an optional model for open-ended conversation, give it constrained content and a rubric. Treat uncertain grading as inconclusive and verify with a follow-up or a human reviewer. Keep curriculum, scheduling, grades, and mastery state under app control.

**Example lesson on where something is.** Show a scene with a book on a table. Ask “Where is the book? Answer in Mandarin.” If the learner uses 有 to answer where a known object is, the next turn could ask “Which sentence answers ‘Where is the book?’” with 书在桌子上 and 桌子上有一本书 as options. If the distinction still fails, explain it briefly and give a different object and location to describe. Later, use an audio-only example to check listening and a novel scene without options to check production. Track each modality on its own evidence.

## 5. Evidence, progress, and review

| Level | Required performance |
|---|---|
| **0** | No demonstrated familiarity. Display **Not assessed** separately when evidence is missing. |
| **1** | Recognizes the form or concept as familiar in supported contexts. |
| **2** | Can interpret it or follow a worked example with support. |
| **3** | Can perform the skill with guidance or a scaffold. |
| **4** | Can perform independently in fresh contexts, including unprompted recall. |
| **5** | Can transfer the skill to a tricky case, defend the answer, and explain the distinction clearly enough to teach it. The explanation may be in English. |

- Raise a level only after at least two independent checks justify the new level, including one unprompted retrieval after intervening work or in a later session. For a receptive skill, retrieval can mean identifying meaning from a new audio or Hanzi stimulus without an answer cue. Different item instances must use meaningfully different contexts. Track help, item exposure, modality, and timing. Credit only the highest level supported by the item and the performance.
- Use separate mastery evidence for listening, reading, typed production, and speech where applicable. Multiple-choice recognition, pinyin-only output, copied answers, self-reported knowledge, and immediately prompted recall can inform placement or practice at the appropriate level. They cannot substitute for an independent Hanzi, listening, or spoken check.
- Schedule direct reviews with a simple configurable starting ladder such as 1, 3, 7, 14, and 30 days. Advance on independent success. A valid failed review lowers the earned level by one, resets the interval, and schedules targeted remediation, a fresh check, and later review. Group related retries into one review event. A microphone failure, grading uncertainty, or skipped item leaves the skill level unchanged.
- Choose the next task using due review, prerequisite gaps, recent mistakes, readiness, and the learner’s selected focus. Offer 5-, 10-, and 20-minute practice sessions. Interleave several skills and modalities. In a short session with a backlog, prioritize overdue and recently missed skills and carry work forward.
- Give partial review credit for a component skill only when the item explicitly tests it and the response demonstrates it. For example, independently ordering 两杯水 can support classifier production when the learner supplies 两杯 and the rubric checks the quantity and classifier. Hearing the same phrase in the prompt yields no production credit. Cap accumulated indirect credit below the amount needed to advance a direct review interval, and require direct checks for level promotion.
- Update the interactive progress map after every earned level change and when the learner requests **show progress**. Show prerequisite links, current focus, levels, due reviews, and the latest reason for a change. Calculate overall progress from required skill levels capped at the selected target, divided by the total target points. Display official curriculum coverage separately. Offer a copyable Unicode text map with ten-block bars using U+2588 and U+2591, such as **Location phrases  ████████░░  4/5**. Show **Current focus** and **Not assessed** as text. In the tutor, keep progress beside or above the learning turn so the turn still ends on the question.

## 6. Exercise formats, audio, and scoring

Implement real interactions for audio comprehension, Hanzi reading, tone discrimination, typing from context, word ordering, error diagnosis, short passages, and roleplay. Use multiple choice for the forms of recognition it actually tests. Use typed, spoken, or structured constructive output when assessing production. In roleplay, keep one scenario across a series of turns and vary a detail based on what the learner said.

- Provide real Mandarin playback with replay and optional slower practice playback. Use bundled, appropriately licensed audio for assessed prompts or a verified Mandarin playback source. Browser Mandarin TTS is acceptable when it speaks the intended prompt accurately. Validate high-risk readings such as homographs and tone contrasts. Detect unsupported audio and explain how the learner can complete that check later. In listening assessments, keep transcripts and pinyin hidden until submission. A transcript-based alternative counts toward reading.
- Support optional microphone recording, playback, and comparison with model audio. Speech recognition can suggest a transcript for review. Score tone or pronunciation only with audio-aware feedback or a human reviewer who can hear the recording. Where automatic speech assessment is unavailable, provide a reviewer mode with a concrete rubric for intelligibility, target form, and communicative success. Show the basis of the assessment and keep the spoken outcome pending until evidence is available. Let the learner continue with the other skills in the meantime.
- Handle common punctuation and whitespace variants, tone marks and tone numbers where pinyin is requested, neutral-tone conventions, and valid alternative wordings. Ignore casing only when immaterial. Preserve character and tone distinctions that a task tests. Respect Chinese input method composition, including Enter while the learner is selecting a character. Score grammar questions by meaning and required structure instead of matching one model string.

Use these sample exercise specifications as models for the content bank. Check all words against the selected syllabus and current vocabulary limits.

| Skill | Learner prompt and interaction | What earns credit |
|---|---|---|
| P1 | Play calibrated recordings of mā and mǎ in random order. Ask which clip has the first tone. Later, play a new syllable once and ask for its tone without showing options. | The first item measures recognition. The later item tests independent tone identification. |
| L1 | Show one object near the speaker and one far away. Ask which demonstrative refers to the far object. On a later turn, move the speaker and ask the learner to describe the new viewpoint. | Judge 这 and 那 from the speaking character’s location. For 他 and 她, assess the written forms or give spoken context that establishes the referent. |
| Q2 | Show two cups of water on a menu and ask the learner to order that quantity. On review, change the object and quantity. | Require the correct quantity and a suitable classifier in the response. Accept natural ways of placing the order. |
| C2 | Show a new short message in familiar Hanzi, such as 明天上午九点，我在学校。 Ask when the person will be at school. | Require the day, part of day, and time if the prompt asks for all three. Give partial evidence for details actually recovered. |
| L3 | Present a room with two cups and a separate bag. Ask what is on the table. In a later turn, introduce a specific cup and ask where that cup is. | Require the response to fit the information being requested. For a level 5 check, ask the learner to explain why the two situations invite different sentence patterns and handle a new example. |

## 7. Mastery and final assessment

Support **Independent** at level 4 and **Full mastery** at level 5 for all required skills. Default to Full mastery for this brief. The learner can change the target and see the effect on progress.

Once every required skill reaches the chosen target and the syllabus coverage audit is complete, unlock a mixed final assessment. The assessment may span sessions. Include at least one fresh item for each required skill, plus an integrative scenario. For example, the learner listens to a meeting plan, reads a short message with a changed time, asks where to meet, and responds with the correct time and place. Score each assessed skill explicitly and require a pass on each skill and on the integrative task. Withhold feedback until the assessment ends.

If any required criterion fails, show the affected skills and return to targeted practice, then reassess using fresh items. Persist successful evidence and use a fresh mixed form for the next completion attempt. After a pass, show the final map, the weakest areas based on evidence, and the scheduled maintenance review. Label the outcome as course mastery. An optional exam-style practice report can use official sample-paper formats once verified.

## 8. App interface and persistence

- Build an original, responsive interface with **Today**, **Skill Map**, **Tutor**, and **Assessment**. The Today screen should offer one recommended next action and show what is due. The Tutor should give the prompt and response area visual priority. Use legible Hanzi, keyboard navigation, visible focus, accessible progress information, and useful mobile layouts.
- Support **show progress**, **harder**, **easier**, **just tell me**, **save state**, and **resume from:** as visible actions and typed commands in the Tutor. A difficulty adjustment changes the next practice item without editing mastery. **Just tell me** reveals the answer for the current question only, records the attempt as assisted, and resumes Socratic tutoring on the next question.
- Persist progress locally by default. Export a compact, versioned state as copyable JSON that includes the course version, target, focus, skill levels and evidence summary, misconceptions, exposure, due dates, assessment status, and current session position. Validate imports before changing progress. Show an understandable error for invalid or incompatible state. Preserve enough session context to resume the pending question or assessment turn without duplicating credit.
- Reuse the existing stack if present. For a new project, use React, TypeScript, and Vite with bundled curriculum data. The core app should run without accounts, paid API keys, or a language model. Make any remote audio or grading dependency explicit and usable only when configured. Keep microphone recordings local by default. Verify the build and browser flows before handing it over.

## 9. Acceptance checks

1. Complete a five-question partial diagnostic. Verify there is one question at a time, feedback is withheld, and untested skills remain visibly unassessed.
2. Give a wrong location answer. Verify the tutor narrows its question, explains only after the allowed attempts, and retests with a new example. Check that an immediate correction cannot count as delayed mastery evidence.
3. Verify that repeated success on one item cannot raise a level, that a fresh delayed check can contribute, and that failed scheduled review lowers the relevant skill and creates a retry.
4. Verify prerequisite ordering, learner overrides, score attribution by modality, and a cumulative coverage audit against the selected official syllabus.
5. Switch off Mandarin audio and microphone access. Verify that alternate practice works and the app leaves the missing listening or speech evidence pending.
6. Verify reload and state export/import in the middle of practice and final assessment. Verify typing with a Chinese IME, keyboard-only use, and a narrow mobile layout.
7. Verify both final-assessment paths by completing a passing attempt and an attempt with a weak subskill. Verify coverage of all required skills plus an integrative scenario.

## Source references

- [Official HSK 3.0 syllabus, November 2025](https://download.chinesetest.cn/newhsk-site/Syllabus/H_DG_1110.pdf)
- [Chinese Test Service HSK overview and sample-paper resources](https://www.chinesetest.cn/HSK?lang=en)
- [Math Academy’s approach to diagnostic placement, mastery, and mixed practice](https://www.mathacademy.com/how-it-works)
- [Math Academy’s explanation of knowledge graphs and fractional implicit repetition](https://www.mathacademy.com/how-our-ai-works)
