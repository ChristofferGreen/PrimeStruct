# Roleplay review, December 2026

Native-speaker review sheet for the multi-turn text roleplays (`course/roleplays.json`, TODO-6950 and TODO-6951). No
native speaker has read these yet; the review is tracked by TODO-6888. Please check that every partner line and every
accepted answer is correct, natural Mandarin a learner may say, that the English glosses are right, and that the needs
words (below) do not let a wrong answer through or refuse a right one.

## How an answer is judged

The engine is `engine_roleplay.prime` (`roleplay_grade`). For the turn the learner is on, only the replies that follow
the learner's previous answer count (a reply or line marked "after answer `key`").

1. **Right**: the answer equals one of a reply's accepted answers, compared without spaces and punctuation, with
   full-width letters folded and the standard equivalents written as one form (哪里/哪儿, 这里/这儿, 那里/那儿 ...).
2. **In the learner's own words** (any other text):
   - it must be written in Chinese characters;
   - each clause (text between punctuation marks) is cut into course words by longest match, the names of the
     scenario first; a part that is no course word makes the answer wrong ("not a word of this course");
   - the first reply whose **needs** the answer has (every space-separated group, `a/b` meaning either word) and none of
     whose **avoid** words it has is the reply it meets; none: wrong, and the page shows the turn's hint;
   - the slot grader (`engine_slots.prime`) then judges every pair of neighbouring words of each clause: a pair a rule
     refuses, or a broken pattern (吗 not last, two actions, a measure word that does not fit), makes it wrong with the
     rule's reason; a pair no rule covers lets it pass as **not fully checked** (the page says what it could not check
     and shows the model answer); otherwise it passes as **own words**.
3. A turn that does not pass is asked again. After two misses, or when the learner asks ("Show me an answer"), the page
   shows the model answer (the first accepted answer of the first reply) with its pinyin and meaning.

The reply the answer met decides the partner's next lines (their "after answer" key). Nothing is recorded: the
conversation travels in the form, and the learner's progress is not changed. `check_hsk1_course.py` checks that every
accepted answer is made of course words, meets the needs of its own reply first and is not refused by a slot rule.

## A new classmate (`RP-classmate`)

Task `T-personal-info`: ask and answer personal information: name, nationality, age, likes, habits, family, friends, skills.

Setting: Your first day at a new school. A classmate, 王红 (Wáng Hóng), comes over to talk. In this talk your name is 大卫 (Dàwèi).

### Turn 1

- 王红: 你好！我叫王红。你叫什么名字？ (nǐhǎo! wǒ jiào wánghóng. nǐ jiào shénme míngzi?) "Hello! My name is Wang Hong. What is your name?"
- Task for the learner: Say hello and tell her your name, 大卫 (Dàwèi).
- Hint on a reply that does not answer: Say your name with 叫 or 是: 我叫大卫.
- Reply (no key): model 你好！我叫大卫。 (nǐhǎo! wǒ jiào dàwèi.) "Hello! My name is Dawei."; needs: ~大卫:dàwèi
  - accepted: 你好！我叫大卫。 / 我叫大卫 / 你好，我是大卫 / 我是大卫 / 大卫 / 我的名字是大卫 / 你好，我的名字是大卫 / 王红你好，我叫大卫 / 你好王红，我叫大卫

### Turn 2

- 王红: 认识你很高兴！你是中国人吗？ (rènshi nǐ hěn gāoxìng! nǐ shì Zhōngguó rén ma?) "Nice to meet you! Are you Chinese?"
- Task for the learner: Say whether you are Chinese: yes or no.
- Hint on a reply that does not answer: Answer with 是 (yes) or 不是 (no).
- Reply `no`: model 不是，我不是中国人。 (bù shì, wǒ bù shì Zhōngguó rén.) "No, I am not Chinese."; needs: 不 是
  - accepted: 不是，我不是中国人。 / 不是 / 我不是中国人 / 不是，我不是 / 我不是 / 认识你很高兴，我不是中国人
- Reply `yes`: model 是，我是中国人。 (shì, wǒ shì Zhōngguó rén.) "Yes, I am Chinese."; needs: 是/对; avoid: 不
  - accepted: 是，我是中国人。 / 是 / 是的 / 我是中国人 / 对，我是中国人 / 对 / 是的，我是中国人 / 认识你很高兴，我是中国人

### Turn 3

- 王红: 我也是中国人。 (wǒ yě shì Zhōngguó rén.) "I am Chinese too." *(after answer `yes`)*
- 王红: 你的汉语很好！ (nǐ de Hànyǔ hěn hǎo!) "Your Chinese is very good!" *(after answer `no`)*
- 王红: 你今年多大？ (nǐ jīnnián duō dà?) "How old are you?"
- Task for the learner: Say how old you are, for example twenty (二十岁).
- Hint on a reply that does not answer: Give your age with 岁: 我二十岁.
- Reply (no key): model 我今年二十岁。 (wǒ jīnnián èr shí suì.) "I am twenty this year."; needs: 岁
  - accepted: 我今年二十岁。 / 我二十岁 / 二十岁 / 今年二十岁 / 我今年二十岁了

### Turn 4

- 王红: 你喜欢喝什么？ (nǐ xǐhuan hē shénme?) "What do you like to drink?"
- Task for the learner: Say what you like to drink: tea (茶), water (水) or milk (牛奶).
- Hint on a reply that does not answer: Name a drink: 我喜欢喝茶.
- Reply `tea`: model 我喜欢喝茶。 (wǒ xǐhuan hē chá.) "I like to drink tea."; needs: 茶
  - accepted: 我喜欢喝茶。 / 喜欢喝茶 / 我喜欢茶 / 茶 / 喝茶 / 我爱喝茶
- Reply `milk`: model 我喜欢喝牛奶。 (wǒ xǐhuan hē niúnǎi.) "I like to drink milk."; needs: 牛奶
  - accepted: 我喜欢喝牛奶。 / 喜欢喝牛奶 / 我喜欢牛奶 / 牛奶 / 喝牛奶 / 我爱喝牛奶
- Reply `water`: model 我喜欢喝水。 (wǒ xǐhuan hē shuǐ.) "I like to drink water."; needs: 水
  - accepted: 我喜欢喝水。 / 喜欢喝水 / 我喜欢水 / 水 / 喝水 / 我爱喝水

### Turn 5

- 王红: 我也喜欢喝茶！ (wǒ yě xǐhuan hē chá!) "I like tea too!" *(after answer `tea`)*
- 王红: 我也喜欢喝牛奶！ (wǒ yě xǐhuan hē niúnǎi!) "I like milk too!" *(after answer `milk`)*
- 王红: 我也喜欢喝水！ (wǒ yě xǐhuan hē shuǐ!) "I like water too!" *(after answer `water`)*
- 王红: 好，明天见！ (hǎo, míngtiān jiàn!) "OK, see you tomorrow!"
- Task for the learner: Say goodbye.
- Hint on a reply that does not answer: Say goodbye with 再见 or 明天见.
- Reply (no key): model 明天见！ (míngtiān jiàn!) "See you tomorrow!"; needs: 见/再见
  - accepted: 明天见！ / 再见！ / 明天见 / 好，再见 / 好，明天见 / 再见，明天见

## Going to the cinema (`RP-cinema`)

Task `T-event-info`: ask and answer event information: date, time, place, direction, people taking part, phone numbers.

Setting: Your friend 李明 (Lǐ Míng) phones you about tomorrow.

### Turn 1

- 李明: 喂，你好！明天你有时间吗？ (wèi, nǐhǎo! míngtiān nǐ yǒu shíjiān ma?) "Hello? Do you have time tomorrow?"
- Task for the learner: Say yes, you have time tomorrow.
- Hint on a reply that does not answer: Say that you have time: 我有时间.
- Reply (no key): model 有，我明天有时间。 (yǒu, wǒ míngtiān yǒu shíjiān.) "Yes, I have time tomorrow."; needs: 有; avoid: 不 没
  - accepted: 有，我明天有时间。 / 有 / 我有时间 / 有时间 / 明天有时间 / 我明天有时间 / 有，我有时间 / 你好，我明天有时间

### Turn 2

- 李明: 我们去看电影，好吗？ (wǒmen qù kàn diànyǐng, hǎo ma?) "Shall we go and see a film?"
- Task for the learner: Say OK and ask what time.
- Hint on a reply that does not answer: Ask the time with 几点.
- Reply (no key): model 好，几点去？ (hǎo, jǐ diǎn qù?) "OK, what time shall we go?"; needs: 几 点
  - accepted: 好，几点去？ / 好，几点 / 好的，几点去 / 好，我们几点去 / 几点去 / 几点 / 好，我们几点见 / 几点见

### Turn 3

- 李明: 下午三点。我们在哪儿见？ (xiàwǔ sān diǎn. wǒmen zài nǎr jiàn?) "At three in the afternoon. Where shall we meet?"
- Task for the learner: Say where to meet: at the cinema (电影院) or at school (学校).
- Hint on a reply that does not answer: Name the place: 在电影院见.
- Reply `cinema`: model 在电影院见。 (zài diànyǐngyuàn jiàn.) "Let's meet at the cinema."; needs: 电影院
  - accepted: 在电影院见。 / 在电影院 / 电影院 / 在电影院见吧 / 我们在电影院见
- Reply `school`: model 在学校见。 (zài xuéxiào jiàn.) "Let's meet at school."; needs: 学校
  - accepted: 在学校见。 / 在学校 / 学校 / 在学校见吧 / 我们在学校见

### Turn 4

- 李明: 好，三点在电影院见。 (hǎo, sān diǎn zài diànyǐngyuàn jiàn.) "OK, three o'clock at the cinema." *(after answer `cinema`)*
- 李明: 好，三点在学校见。 (hǎo, sān diǎn zài xuéxiào jiàn.) "OK, three o'clock at school." *(after answer `school`)*
- 李明: 你妹妹也来吗？ (nǐ mèimei yě lái ma?) "Is your younger sister coming too?"
- Task for the learner: Say whether your younger sister is coming too.
- Hint on a reply that does not answer: Answer with 来 (she comes) or 不来 (she does not).
- Reply `no`: model 不来，她很忙。 (bù lái, tā hěn máng.) "No, she is busy."; needs: 不/忙
  - accepted: 不来，她很忙。 / 不来 / 她不来 / 她不来，她很忙 / 她很忙，不来 / 她很忙
- Reply `yes`: model 来，她也来。 (lái, tā yě lái.) "Yes, she is coming too."; needs: 来/去; avoid: 不
  - accepted: 来，她也来。 / 来 / 她也来 / 她来 / 她也去 / 也来

### Turn 5

- 李明: 太好了！ (tài hǎo le!) "Great!" *(after answer `yes`)*
- 李明: 没关系。 (méiguānxi.) "That's all right." *(after answer `no`)*
- 李明: 明天见！ (míngtiān jiàn!) "See you tomorrow!"
- Task for the learner: Say goodbye.
- Hint on a reply that does not answer: Say goodbye with 再见 or 明天见.
- Reply (no key): model 明天见！ (míngtiān jiàn!) "See you tomorrow!"; needs: 见/再见
  - accepted: 明天见！ / 再见！ / 明天见 / 好，再见 / 好，明天见 / 再见，明天见

## Whose book is it? (`RP-whose-book`)

Task `T-object-info`: ask and answer information about things: names, size, quantity, quality, owner.

Setting: After class your classmate 张伟 (Zhāng Wěi) sees a book on your table.

### Turn 1

- 张伟: 这是什么书？ (zhè shì shénme shū?) "What book is this?"
- Task for the learner: Say it is a Chinese book (汉语书).
- Hint on a reply that does not answer: Name the book: 这是汉语书.
- Reply (no key): model 这是汉语书。 (zhè shì Hànyǔ shū.) "It is a Chinese book."; needs: 汉语/中文 书
  - accepted: 这是汉语书。 / 汉语书 / 是汉语书 / 这是一本汉语书 / 这是我的汉语书 / 这是中文书 / 中文书 / 是中文书

### Turn 2

- 张伟: 这本书是谁的？ (zhè běn shū shì shéi/shuí de?) "Whose is this book?"
- Task for the learner: Say it is yours, or that it is your teacher's (老师的).
- Hint on a reply that does not answer: Say whose it is with 的: 是我的 or 是老师的.
- Reply `teacher`: model 是老师的。 (shì lǎoshī de.) "It is the teacher's."; needs: 老师
  - accepted: 是老师的。 / 老师的 / 这本书是老师的 / 是我们老师的 / 这是老师的书 / 不是我的，是老师的
- Reply `mine`: model 是我的。 (shì wǒ de.) "It is mine."; needs: 我; avoid: 不
  - accepted: 是我的。 / 我的 / 这本书是我的 / 这是我的书 / 是我的书 / 这是我的

### Turn 3

- 张伟: 你的书很好看！ (nǐ de shū hěn hǎokàn!) "Your book looks nice!" *(after answer `mine`)*
- 张伟: 老师的书很好看！ (lǎoshī de shū hěn hǎokàn!) "The teacher's book looks nice!" *(after answer `teacher`)*
- 张伟: 你有几本汉语书？ (nǐ yǒu jǐ běn Hànyǔ shū?) "How many Chinese books do you have?"
- Task for the learner: Say how many you have, for example three (三本).
- Hint on a reply that does not answer: Give a number with 本: 我有三本.
- Reply (no key): model 我有三本。 (wǒ yǒu sān běn.) "I have three."; needs: 本
  - accepted: 我有三本。 / 三本 / 有三本 / 我有三本汉语书 / 三本汉语书 / 我有三本书

### Turn 4

- 张伟: 我有两本。这个杯子是你的吗？ (wǒ yǒu liǎng běn. zhège bēizi shì nǐ de ma?) "I have two. Is this cup yours?"
- Task for the learner: Say whether the cup is yours.
- Hint on a reply that does not answer: Answer with 是 (yes) or 不是 (no).
- Reply `no`: model 不是，不是我的。 (bù shì, bù shì wǒ de.) "No, it is not mine."; needs: 不
  - accepted: 不是，不是我的。 / 不是 / 不是我的 / 这个杯子不是我的 / 不是我的杯子
- Reply `yes`: model 是，是我的。 (shì, shì wǒ de.) "Yes, it is mine."; needs: 是/对/我; avoid: 不
  - accepted: 是，是我的。 / 是 / 是我的 / 这是我的杯子 / 对，是我的 / 对 / 是的

### Turn 5

- 张伟: 给你。 (gěi nǐ.) "Here you are." *(after answer `yes`)*
- 张伟: 好，我去问老师。 (hǎo, wǒ qù wèn lǎoshī.) "OK, I will go and ask the teacher." *(after answer `no`)*
- Task for the learner: Thank him, or say goodbye.
- Hint on a reply that does not answer: Say 谢谢 or 再见.
- Reply `thanks`: model 谢谢！ (xièxie!) "Thank you!"; needs: 谢谢
  - accepted: 谢谢！ / 谢谢你 / 谢谢，再见 / 好，谢谢
- Reply `bye`: model 再见！ (zàijiàn!) "Goodbye!"; needs: 见/再见
  - accepted: 再见！ / 好，再见 / 明天见

### Ending

- 张伟: 不客气！ (búkèqi!) "You're welcome!" *(after answer `thanks`)*
- 张伟: 再见！ (zàijiàn!) "Goodbye!" *(after answer `bye`)*

## The weather on the phone (`RP-weather-call`)

Task `T-weather`: ask and answer about the weather: hot or cold, good or bad, rain and snow.

Setting: Your friend 李明 (Lǐ Míng) phones you from another city.

### Turn 1

- 李明: 喂！今天你那儿天气怎么样？ (wèi! jīntiān nǐ nàr tiānqì zěnmeyàng?) "Hello! What is the weather like where you are today?"
- Task for the learner: Say it is very cold (冷) or very hot (热) today.
- Hint on a reply that does not answer: Use 冷 (cold) or 热 (hot): 今天很冷.
- Reply `cold`: model 今天很冷。 (jīntiān hěn lěng.) "It is very cold today."; needs: 冷
  - accepted: 今天很冷。 / 很冷 / 今天天气很冷 / 太冷了 / 今天太冷了 / 冷 / 天气很冷 / 我这儿很冷 / 今天非常冷
- Reply `hot`: model 今天很热。 (jīntiān hěn rè.) "It is very hot today."; needs: 热
  - accepted: 今天很热。 / 很热 / 今天天气很热 / 太热了 / 今天太热了 / 热 / 天气很热 / 我这儿很热 / 今天非常热

### Turn 2

- 李明: 我这儿也很冷。 (wǒ zhèr yě hěn lěng.) "It is cold here too." *(after answer `cold`)*
- 李明: 我这儿也很热。 (wǒ zhèr yě hěn rè.) "It is hot here too." *(after answer `hot`)*
- 李明: 你那儿下雨吗？ (nǐ nàr xiàyǔ ma?) "Is it raining where you are?"
- Task for the learner: Say whether it is raining.
- Hint on a reply that does not answer: Use 下雨 (to rain), or 不下雨 for no.
- Reply `dry`: model 不下雨。 (bù xiàyǔ.) "No, it is not raining."; needs: 不/没/没有
  - accepted: 不下雨。 / 不下 / 没下雨 / 今天不下雨 / 没有
- Reply `rain`: model 下雨了。 (xiàyǔ le.) "Yes, it is raining."; needs: 下雨; avoid: 不 没 没有
  - accepted: 下雨了。 / 下雨 / 在下雨 / 今天下雨了 / 正在下雨

### Turn 3

- 李明: 你在家休息吧！ (nǐ zài jiā xiūxi ba!) "Stay at home and rest!" *(after answer `rain`)*
- 李明: 太好了！ (tài hǎo le!) "Great!" *(after answer `dry`)*
- 李明: 明天天气怎么样？ (míngtiān tiānqì zěnmeyàng?) "What will the weather be like tomorrow?"
- Task for the learner: Say whether the weather will be good (好) or not good (不好) tomorrow.
- Hint on a reply that does not answer: Use 好 or 不好: 明天天气很好.
- Reply `bad`: model 明天天气不好。 (míngtiān tiānqì bù hǎo.) "The weather will not be good tomorrow."; needs: 不 好
  - accepted: 明天天气不好。 / 不好 / 明天不好 / 天气不好 / 明天天气不太好 / 不太好
- Reply `good`: model 明天天气很好。 (míngtiān tiānqì hěn hǎo.) "The weather will be good tomorrow."; needs: 好; avoid: 不
  - accepted: 明天天气很好。 / 明天很好 / 很好 / 天气很好 / 明天天气好 / 好

### Turn 4

- 李明: 好，明天我去看你！再见！ (hǎo, míngtiān wǒ qù kàn nǐ! zàijiàn!) "Good, I will come and see you tomorrow! Bye!" *(after answer `good`)*
- 李明: 你要多穿衣服。再见！ (nǐ yào duō chuān yīfu. zàijiàn!) "Wear warm clothes. Bye!" *(after answer `bad`)*
- Task for the learner: Say goodbye (you may thank him first).
- Hint on a reply that does not answer: Say goodbye with 再见.
- Reply (no key): model 再见！ (zàijiàn!) "Goodbye!"; needs: 见/再见
  - accepted: 再见！ / 好，再见 / 谢谢，再见 / 明天见 / 好的，再见 / 谢谢你，再见

## Your new room (`RP-new-room`)

Task `T-environment`: ask and answer about a place: size, quality, direction, likes and dislikes.

Setting: Your friend 王红 (Wáng Hóng) visits your new home.

### Turn 1

- 王红: 这是你的新房间吗？ (zhè shì nǐ de xīn fángjiān ma?) "Is this your new room?"
- Task for the learner: Say yes, it is your new room.
- Hint on a reply that does not answer: Answer with 是: 是，这是我的新房间.
- Reply (no key): model 是，这是我的新房间。 (shì, zhè shì wǒ de xīn fángjiān.) "Yes, this is my new room."; needs: 是/对; avoid: 不
  - accepted: 是，这是我的新房间。 / 是 / 是的 / 对 / 这是我的新房间 / 是我的新房间 / 对，这是我的房间 / 是，这是我的房间 / 这是我的房间

### Turn 2

- 王红: 你的房间很大！你喜欢吗？ (nǐ de fángjiān hěn dà! nǐ xǐhuan ma?) "Your room is big! Do you like it?"
- Task for the learner: Say you like it very much.
- Hint on a reply that does not answer: Use 喜欢 (to like): 我很喜欢.
- Reply (no key): model 我很喜欢。 (wǒ hěn xǐhuan.) "I like it very much."; needs: 喜欢; avoid: 不
  - accepted: 我很喜欢。 / 很喜欢 / 喜欢 / 我喜欢 / 我非常喜欢 / 非常喜欢 / 我很喜欢这个房间 / 我很喜欢我的房间

### Turn 3

- 王红: 你的电脑在哪儿？ (nǐ de diànnǎo zài nǎr?) "Where is your computer?"
- Task for the learner: Say it is on the table (桌子上) or over there (那儿).
- Hint on a reply that does not answer: Say the place with 在: 在桌子上.
- Reply `table`: model 在桌子上。 (zài zhuōzi shàng.) "It is on the table."; needs: 桌子
  - accepted: 在桌子上。 / 桌子上 / 电脑在桌子上 / 在那个桌子上 / 在我的桌子上
- Reply `there`: model 在那儿。 (zài nàr.) "It is over there."; needs: 那儿/那边/那里
  - accepted: 在那儿。 / 那儿 / 在那边 / 在那里 / 电脑在那儿 / 那边

### Turn 4

- 王红: 我看见了。这个桌子很漂亮！ (wǒ kànjiàn le. zhège zhuōzi hěn piàoliang!) "I see it. This table is very pretty!" *(after answer `table`)*
- 王红: 我看见了。那个电脑很漂亮！ (wǒ kànjiàn le. nàge diànnǎo hěn piàoliang!) "I see it. That computer is very nice!" *(after answer `there`)*
- 王红: 你家有几个房间？ (nǐ jiā yǒu jǐ gè fángjiān?) "How many rooms does your home have?"
- Task for the learner: Say how many rooms there are, for example three (三个).
- Hint on a reply that does not answer: Give a number with 个: 有三个房间.
- Reply (no key): model 有三个房间。 (yǒu sān gè fángjiān.) "There are three rooms."; needs: 个/房间
  - accepted: 有三个房间。 / 三个 / 有三个 / 我家有三个房间 / 三个房间 / 我家有三个

### Turn 5

- 王红: 你家很大，我很喜欢！ (nǐ jiā hěn dà, wǒ hěn xǐhuan!) "Your home is big. I like it a lot!"
- Task for the learner: Thank her.
- Hint on a reply that does not answer: Say 谢谢.
- Reply (no key): model 谢谢！ (xièxie!) "Thank you!"; needs: 谢谢
  - accepted: 谢谢！ / 谢谢你 / 谢谢，我也很喜欢 / 谢谢你，我也很喜欢

## Late for class (`RP-late-for-class`)

Task `T-courtesy`: everyday exchanges: greetings, thanks, apologies, partings, introductions, requests and choices.

Setting: You are late for your Chinese class. Your teacher (老师) is there with a new classmate, 李明 (Lǐ Míng).

### Turn 1

- 老师: 你来了！ (nǐ lái le!) "Here you are!"
- Task for the learner: Say sorry to your teacher.
- Hint on a reply that does not answer: Say sorry with 对不起.
- Reply (no key): model 对不起，老师！ (duìbuqǐ, lǎoshī!) "Sorry, teacher!"; needs: 对不起
  - accepted: 对不起，老师！ / 老师，对不起 / 对不起 / 对不起，我来晚了 / 老师，对不起，我来晚了 / 对不起，老师，我来晚了

### Turn 2

- 老师: 没关系，请坐。这是我们的新同学，李明。 (méiguānxi, qǐng zuò. zhè shì wǒmen de xīn tóngxué, lǐmíng.) "That's all right, please sit down. This is our new classmate, Li Ming."
- Task for the learner: Say hello to 李明 (Lǐ Míng).
- Hint on a reply that does not answer: Greet him with 你好.
- Reply (no key): model 你好！ (nǐhǎo!) "Hello!"; needs: 你好/高兴
  - accepted: 你好！ / 你好，认识你很高兴 / 李明，你好 / 认识你很高兴 / 你好，李明 / 李明你好

### Turn 3

- 李明: 你好！你想坐这儿吗？ (nǐhǎo! nǐ xiǎng zuò zhèr ma?) "Hello! Would you like to sit here?"
- Task for the learner: Say yes and thank him.
- Hint on a reply that does not answer: Thank him with 谢谢.
- Reply (no key): model 好，谢谢！ (hǎo, xièxie!) "Yes, thank you!"; needs: 谢谢
  - accepted: 好，谢谢！ / 谢谢 / 好的，谢谢 / 谢谢你 / 想，谢谢 / 好，谢谢你

### Turn 4

- 李明: 不客气。你要喝水吗？ (búkèqi. nǐ yào hē shuǐ ma?) "You're welcome. Would you like some water?"
- Task for the learner: Say yes please, or no thank you.
- Hint on a reply that does not answer: Answer with 要 (yes) or 不要 (no), and 谢谢.
- Reply `no`: model 不要，谢谢。 (búyào, xièxie.) "No, thank you."; needs: 不/不要
  - accepted: 不要，谢谢。 / 不要 / 不，谢谢 / 谢谢，不要 / 我不要，谢谢
- Reply `yes`: model 要，谢谢。 (yào, xièxie.) "Yes, thank you."; needs: 要/好; avoid: 不
  - accepted: 要，谢谢。 / 好，谢谢 / 要 / 好 / 好的，谢谢 / 谢谢，我要 / 我要，谢谢

### Turn 5

- 李明: 给你。 (gěi nǐ.) "Here you are." *(after answer `yes`)*
- 老师: 下课了！同学们，再见！ (xiàkè le! tóngxué men, zàijiàn!) "Class is over! Goodbye, everyone!"
- Task for the learner: Say goodbye to your teacher.
- Hint on a reply that does not answer: Say goodbye with 再见.
- Reply (no key): model 老师再见！ (lǎoshī zàijiàn!) "Goodbye, teacher!"; needs: 见/再见
  - accepted: 老师再见！ / 再见 / 老师，再见 / 再见，老师 / 明天见 / 老师，明天见

## What's for dinner? (`RP-dinner`)

Task `T-food`: ask and answer about food and drink: wishes, who eats, favourite food, meals, cooking.

Setting: It is the afternoon, at home. Your mother (妈妈) asks about dinner.

### Turn 1

- 妈妈: 晚上你想吃什么？ (wǎnshang nǐ xiǎng chī shénme?) "What would you like to eat this evening?"
- Task for the learner: Say what you want to eat: dumplings (饺子) or rice (米饭).
- Hint on a reply that does not answer: Name the food: 我想吃饺子.
- Reply `jiaozi`: model 我想吃饺子。 (wǒ xiǎng chī jiǎozi.) "I want to eat dumplings."; needs: 饺子
  - accepted: 我想吃饺子。 / 饺子 / 想吃饺子 / 我要吃饺子 / 吃饺子 / 我要饺子
- Reply `rice`: model 我想吃米饭。 (wǒ xiǎng chī mǐfàn.) "I want to eat rice."; needs: 米饭
  - accepted: 我想吃米饭。 / 米饭 / 想吃米饭 / 我要吃米饭 / 吃米饭 / 我要米饭

### Turn 2

- 妈妈: 好，晚上我们吃饺子。 (hǎo, wǎnshang wǒmen chī jiǎozi.) "OK, we will have dumplings this evening." *(after answer `jiaozi`)*
- 妈妈: 好，晚上我们吃米饭。 (hǎo, wǎnshang wǒmen chī mǐfàn.) "OK, we will have rice this evening." *(after answer `rice`)*
- 妈妈: 你想喝什么？ (nǐ xiǎng hē shénme?) "What would you like to drink?"
- Task for the learner: Say what you want to drink: tea (茶), water (水) or milk (牛奶).
- Hint on a reply that does not answer: Name a drink: 我想喝茶.
- Reply (no key): model 我想喝茶。 (wǒ xiǎng hē chá.) "I want to drink tea."; needs: 茶
  - accepted: 我想喝茶。 / 茶 / 喝茶 / 想喝茶 / 我要喝茶 / 我要茶
- Reply (no key): model 我想喝牛奶。 (wǒ xiǎng hē niúnǎi.) "I want to drink milk."; needs: 牛奶
  - accepted: 我想喝牛奶。 / 牛奶 / 喝牛奶 / 想喝牛奶 / 我要喝牛奶 / 我要牛奶
- Reply (no key): model 我想喝水。 (wǒ xiǎng hē shuǐ.) "I want to drink water."; needs: 水
  - accepted: 我想喝水。 / 水 / 喝水 / 想喝水 / 我要喝水 / 我要水

### Turn 3

- 妈妈: 晚上你的朋友来吃饭吗？ (wǎnshang nǐ de péngyou lái chī fàn ma?) "Is your friend coming for dinner this evening?"
- Task for the learner: Say whether your friend is coming (来) or not (不来).
- Hint on a reply that does not answer: Answer with 来 or 不来.
- Reply `no`: model 不来，他很忙。 (bù lái, tā hěn máng.) "No, he is busy."; needs: 不/忙
  - accepted: 不来，他很忙。 / 不来 / 他不来 / 他今天不来 / 他很忙，不来 / 他很忙
- Reply `yes`: model 他来。 (tā lái.) "Yes, he is coming."; needs: 来; avoid: 不
  - accepted: 他来。 / 来 / 他来吃饭 / 来，他来吃饭 / 他晚上来

### Turn 4

- 妈妈: 好，我做三个人的饭。 (hǎo, wǒ zuò sān gè rén de fàn.) "OK, I will cook for three." *(after answer `yes`)*
- 妈妈: 好，我做两个人的饭。 (hǎo, wǒ zuò liǎng gè rén de fàn.) "OK, I will cook for two." *(after answer `no`)*
- 妈妈: 你会做饭吗？ (nǐ huì zuòfàn ma?) "Can you cook?"
- Task for the learner: Say whether you can cook.
- Hint on a reply that does not answer: Answer with 会 (can) or 不会 (cannot).
- Reply `cannot`: model 我不会做饭。 (wǒ bù huì zuòfàn.) "I cannot cook."; needs: 不 会
  - accepted: 我不会做饭。 / 不会 / 我不会 / 不会做饭
- Reply `can`: model 我会做饭。 (wǒ huì zuòfàn.) "I can cook."; needs: 会; avoid: 不
  - accepted: 我会做饭。 / 会 / 我会 / 会做饭 / 我会一点儿 / 会一点儿 / 我会做一点儿

### Turn 5

- 妈妈: 太好了！你来做饭吧。 (tài hǎo le! nǐ lái zuòfàn ba.) "Great! You do the cooking." *(after answer `can`)*
- 妈妈: 没关系，我来做。 (méiguānxi, wǒ lái zuò.) "Never mind, I will do it." *(after answer `cannot`)*
- Task for the learner: Answer her: say OK (好) or thank her.
- Hint on a reply that does not answer: Say 好 or 谢谢.
- Reply `thanks`: model 谢谢妈妈！ (xièxie māma!) "Thank you, Mum!"; needs: 谢谢
  - accepted: 谢谢妈妈！ / 谢谢 / 谢谢你 / 好，谢谢妈妈 / 好的，谢谢 / 谢谢，妈妈
- Reply `ok`: model 好！ (hǎo!) "OK!"; needs: 好/可以; avoid: 不
  - accepted: 好！ / 好的 / 好，妈妈 / 可以

## Plans for Saturday (`RP-trip`)

Task `T-travel`: ask and answer about travel: way, plan, destination, asking the way.

Setting: Your friend 李明 (Lǐ Míng) asks about your plans for Saturday.

### Turn 1

- 李明: 星期六你去哪儿？ (xīngqī liù nǐ qù nǎr?) "Where are you going on Saturday?"
- Task for the learner: Say you are going to a friend's home (朋友家) or to the university (大学).
- Hint on a reply that does not answer: Say where with 去: 我去朋友家.
- Reply `friend`: model 我去朋友家。 (wǒ qù péngyou jiā.) "I am going to a friend's home."; needs: 朋友 家
  - accepted: 我去朋友家。 / 去朋友家 / 朋友家 / 我去我朋友家 / 星期六我去朋友家 / 我要去朋友家
- Reply `university`: model 我去大学。 (wǒ qù dàxué.) "I am going to the university."; needs: 大学
  - accepted: 我去大学。 / 去大学 / 大学 / 我要去大学 / 星期六我去大学

### Turn 2

- 李明: 你怎么去？ (nǐ zěnme qù?) "How are you getting there?"
- Task for the learner: Say you go by train (坐火车) or by taxi (坐出租车).
- Hint on a reply that does not answer: Say how with 坐: 坐火车去.
- Reply `train`: model 坐火车去。 (zuò huǒchē qù.) "By train."; needs: 火车
  - accepted: 坐火车去。 / 坐火车 / 我坐火车去 / 火车 / 我坐火车
- Reply `taxi`: model 坐出租车去。 (zuò chūzūchē qù.) "By taxi."; needs: 出租车
  - accepted: 坐出租车去。 / 坐出租车 / 我坐出租车去 / 出租车 / 我坐出租车

### Turn 3

- 李明: 坐火车要几个小时？ (zuò huǒchē yào jǐ gè xiǎoshí?) "How many hours does the train take?" *(after answer `train`)*
- 李明: 坐出租车要多少分钟？ (zuò chūzūchē yào duōshao fēnzhōng?) "How many minutes does the taxi take?" *(after answer `taxi`)*
- Task for the learner: Say how long it takes: two hours (两个小时) by train, twenty minutes (二十分钟) by taxi.
- Hint on a reply that does not answer: Give the time with 小时 (hours) or 分钟 (minutes).
- Reply (no key) *(after answer `train`)*: model 两个小时。 (liǎng gè xiǎoshí.) "Two hours."; needs: 小时
  - accepted: 两个小时。 / 两个小时 / 要两个小时 / 三个小时 / 要三个小时
- Reply (no key) *(after answer `taxi`)*: model 二十分钟。 (èr shí fēnzhōng.) "Twenty minutes."; needs: 分钟
  - accepted: 二十分钟。 / 二十分钟 / 要二十分钟 / 三十分钟 / 要三十分钟

### Turn 4

- 李明: 你去那儿做什么？ (nǐ qù nàr zuò shénme?) "What will you do there?"
- Task for the learner: Say you are going to see a friend (看朋友), or to study (学习).
- Hint on a reply that does not answer: Say what you will do: 我去看朋友.
- Reply `see`: model 我去看朋友。 (wǒ qù kàn péngyou.) "I am going to see a friend."; needs: 朋友
  - accepted: 我去看朋友。 / 看朋友 / 去看朋友 / 我去看我的朋友 / 我去看一个朋友
- Reply `study`: model 我去学习。 (wǒ qù xuéxí.) "I am going there to study."; needs: 学习/学
  - accepted: 我去学习。 / 学习 / 去学习 / 我去那儿学习 / 我去学习汉语

### Turn 5

- 李明: 太好了！ (tài hǎo le!) "Great!" *(after answer `see`)*
- 李明: 你很爱学习！ (nǐ hěn ài xuéxí!) "You really like studying!" *(after answer `study`)*
- 李明: 再见！ (zàijiàn!) "Goodbye!"
- Task for the learner: Say goodbye.
- Hint on a reply that does not answer: Say goodbye with 再见.
- Reply (no key): model 再见！ (zàijiàn!) "Goodbye!"; needs: 见/再见
  - accepted: 再见！ / 再见 / 好，再见 / 谢谢，再见

## At the shop (`RP-shop`)

Task `T-goods`: ask and answer about goods: names, prices, availability, wanting to buy.

Setting: You are in a small shop (商店). The shopkeeper is 李先生 (Lǐ xiānsheng, Mr Li).

### Turn 1

- 李先生: 你好！你要买什么？ (nǐhǎo! nǐ yào mǎi shénme?) "Hello! What would you like to buy?"
- Task for the learner: Say you want to buy apples (苹果).
- Hint on a reply that does not answer: Name what you want: 我要买苹果.
- Reply (no key): model 我要买苹果。 (wǒ yào mǎi píngguǒ.) "I want to buy apples."; needs: 苹果
  - accepted: 我要买苹果。 / 买苹果 / 苹果 / 我想买苹果 / 我要苹果 / 我买苹果 / 有苹果吗

### Turn 2

- 李先生: 你要几个？ (nǐ yào jǐ gè?) "How many would you like?"
- Task for the learner: Say how many: for example three (三个).
- Hint on a reply that does not answer: Give a number with 个: 我要三个.
- Reply (no key): model 我要三个。 (wǒ yào sān gè.) "I want three."; needs: 个
  - accepted: 我要三个。 / 三个 / 要三个 / 我买三个 / 三个苹果 / 我要三个苹果

### Turn 3

- 李先生: 好。你还要什么？ (hǎo. nǐ hái yào shénme?) "OK. What else would you like?"
- Task for the learner: Say you also want some bread (面包), or that you want nothing else (不要，谢谢).
- Hint on a reply that does not answer: Say 面包, or 不要，谢谢 for nothing else.
- Reply `none`: model 不要，谢谢。 (búyào, xièxie.) "Nothing else, thank you."; needs: 不/不要
  - accepted: 不要，谢谢。 / 不要 / 不，谢谢
- Reply `bread`: model 我还要面包。 (wǒ hái yào miànbāo.) "I also want some bread."; needs: 面包
  - accepted: 我还要面包。 / 面包 / 还要面包 / 我还要一个面包 / 我要面包 / 我要一个面包

### Turn 4

- 李先生: 好，给你面包。 (hǎo, gěi nǐ miànbāo.) "OK, here is your bread." *(after answer `bread`)*
- 李先生: 好。 (hǎo.) "OK." *(after answer `none`)*
- Task for the learner: Ask how much it is (多少钱).
- Hint on a reply that does not answer: Ask with 多少钱.
- Reply (no key): model 多少钱？ (duōshao qián?) "How much is it?"; needs: 多少 钱
  - accepted: 多少钱？ / 多少钱 / 请问，多少钱 / 这些多少钱

### Turn 5

- 李先生: 二十块钱。 (èr shí kuài qián.) "Twenty yuan."
- Task for the learner: Say it is a little expensive (有点儿贵), or say OK (好).
- Hint on a reply that does not answer: Say 有点儿贵, or 好.
- Reply `dear`: model 有点儿贵。 (yǒudiǎnr guì.) "That's a little expensive."; needs: 贵
  - accepted: 有点儿贵。 / 太贵了 / 有点儿贵 / 很贵 / 贵 / 太贵了吧
- Reply `ok`: model 好，给你。 (hǎo, gěi nǐ.) "OK, here you are."; needs: 好/可以/给; avoid: 不 贵
  - accepted: 好，给你。 / 好 / 好的 / 可以 / 好，给你钱

### Ending

- 李先生: 好，十八块吧！ (hǎo, shí bā kuài ba!) "All right, eighteen yuan then!" *(after answer `dear`)*
- 李先生: 谢谢！再见！ (xièxie! zàijiàn!) "Thank you! Goodbye!" *(after answer `ok`)*

## Ill at home (`RP-ill`)

Task `T-illness`: say you are ill, want to see a doctor, or comfort someone who is ill.

Setting: You are ill at home today. Your classmate 王红 (Wáng Hóng) phones you.

### Turn 1

- 王红: 喂，你好！你怎么了？ (wèi, nǐhǎo! nǐ zěnme le?) "Hello! What's wrong?"
- Task for the learner: Say you are ill (生病了).
- Hint on a reply that does not answer: Say you are ill: 我生病了.
- Reply (no key): model 我生病了。 (wǒ shēngbìng le.) "I am ill."; needs: 病/生病
  - accepted: 我生病了。 / 生病了 / 我病了 / 我今天生病了 / 我生病了，不能去上课

### Turn 2

- 王红: 你去医院了吗？ (nǐ qù yīyuàn le ma?) "Did you go to the hospital?"
- Task for the learner: Say whether you went to the hospital: yes (去了) or not yet (还没有).
- Hint on a reply that does not answer: Answer with 去了 (yes) or 没有 (no).
- Reply `no`: model 还没有。 (hái méiyǒu.) "Not yet."; needs: 没/没有/不
  - accepted: 还没有。 / 没有 / 还没去 / 我没去 / 没去 / 我还没去
- Reply `went`: model 去了。 (qù le.) "Yes, I went."; needs: 去; avoid: 不 没 没有
  - accepted: 去了。 / 去了 / 我去医院了 / 我去了 / 我上午去了 / 去医院了

### Turn 3

- 王红: 你要去医院看病！ (nǐ yào qù yīyuàn kànbìng!) "You should go to the hospital and see a doctor!" *(after answer `no`)*
- 王红: 好。 (hǎo.) "Good." *(after answer `went`)*
- 王红: 你要多休息。 (nǐ yào duō xiūxi.) "You need lots of rest."
- Task for the learner: Thank her.
- Hint on a reply that does not answer: Say 谢谢.
- Reply (no key): model 谢谢！ (xièxie!) "Thank you!"; needs: 谢谢
  - accepted: 谢谢！ / 谢谢你 / 好，谢谢 / 好的，谢谢你

### Turn 4

- 王红: 明天你来上课吗？ (míngtiān nǐ lái shàngkè ma?) "Will you come to class tomorrow?"
- Task for the learner: Say whether you can come tomorrow: yes (能来) or no (不能来).
- Hint on a reply that does not answer: Answer with 能来 or 不能来.
- Reply `no`: model 不能来。 (bù néng lái.) "I can't come."; needs: 不
  - accepted: 不能来。 / 我明天不能来 / 不来 / 不能 / 明天不来 / 我不能来
- Reply `yes`: model 能来。 (néng lái.) "Yes, I can come."; needs: 来/能; avoid: 不
  - accepted: 能来。 / 来 / 我明天来 / 能 / 我能来 / 明天能来

### Turn 5

- 王红: 没关系，你好好休息！ (méiguānxi, nǐhǎo hǎo xiūxi!) "Never mind, get a good rest!" *(after answer `no`)*
- 王红: 太好了，明天见！ (tài hǎo le, míngtiān jiàn!) "Great, see you tomorrow!" *(after answer `yes`)*
- Task for the learner: Say goodbye.
- Hint on a reply that does not answer: Say goodbye with 再见.
- Reply (no key): model 再见！ (zàijiàn!) "Goodbye!"; needs: 见/再见
  - accepted: 再见！ / 再见 / 谢谢，再见 / 好，再见 / 明天见

## Free time (`RP-free-time`)

Task `T-leisure`: ask and answer about leisure activities: reading, singing, watching television.

Setting: Your classmate 张伟 (Zhāng Wěi) asks what you do in your free time.

### Turn 1

- 张伟: 你喜欢做什么？ (nǐ xǐhuan zuò shénme?) "What do you like doing?"
- Task for the learner: Say you like reading (看书), singing (唱歌) or watching television (看电视).
- Hint on a reply that does not answer: Say what you like: 我喜欢看书.
- Reply `read`: model 我喜欢看书。 (wǒ xǐhuan kàn shū.) "I like reading."; needs: 书/读书
  - accepted: 我喜欢看书。 / 看书 / 喜欢看书 / 我爱看书 / 我喜欢读书
- Reply `sing`: model 我喜欢唱歌。 (wǒ xǐhuan chàng gē.) "I like singing."; needs: 唱/歌
  - accepted: 我喜欢唱歌。 / 唱歌 / 喜欢唱歌 / 我爱唱歌
- Reply `tv`: model 我喜欢看电视。 (wǒ xǐhuan kàn diànshì.) "I like watching television."; needs: 电视
  - accepted: 我喜欢看电视。 / 看电视 / 喜欢看电视 / 我爱看电视

### Turn 2

- 张伟: 我也喜欢看书。 (wǒ yě xǐhuan kàn shū.) "I like reading too." *(after answer `read`)*
- 张伟: 我也喜欢唱歌。 (wǒ yě xǐhuan chàng gē.) "I like singing too." *(after answer `sing`)*
- 张伟: 我也喜欢看电视。 (wǒ yě xǐhuan kàn diànshì.) "I like watching television too." *(after answer `tv`)*
- 张伟: 你星期天做什么？ (nǐ xīngqītiān zuò shénme?) "What do you do on Sunday?"
- Task for the learner: Say you rest at home (在家休息) or go to see a film (去看电影).
- Hint on a reply that does not answer: Say what you do: 我在家休息.
- Reply `rest`: model 我在家休息。 (wǒ zài jiā xiūxi.) "I rest at home."; needs: 休息
  - accepted: 我在家休息。 / 在家休息 / 休息 / 我休息 / 星期天我在家休息
- Reply `film`: model 我去看电影。 (wǒ qù kàn diànyǐng.) "I go to see a film."; needs: 电影
  - accepted: 我去看电影。 / 看电影 / 去看电影 / 我看电影 / 星期天我去看电影

### Turn 3

- 张伟: 这个星期天我们去唱歌，好吗？ (zhège xīngqītiān wǒmen qù chàng gē, hǎo ma?) "Shall we go singing this Sunday?" *(after answer `rest`)*
- 张伟: 这个星期天我也去，好吗？ (zhège xīngqītiān wǒ yě qù, hǎo ma?) "May I come too this Sunday?" *(after answer `film`)*
- Task for the learner: Say yes (好).
- Hint on a reply that does not answer: Say 好 or 可以.
- Reply (no key): model 好！ (hǎo!) "OK!"; needs: 好/可以; avoid: 不
  - accepted: 好！ / 好 / 好的 / 可以 / 好，我们去吧

### Turn 4

- 张伟: 我们几点去？ (wǒmen jǐ diǎn qù?) "What time shall we go?"
- Task for the learner: Say a time: for example two in the afternoon (下午两点).
- Hint on a reply that does not answer: Give a time with 点: 下午两点.
- Reply (no key): model 下午两点。 (xiàwǔ liǎng diǎn.) "Two in the afternoon."; needs: 点
  - accepted: 下午两点。 / 下午两点 / 两点 / 两点去 / 我们下午两点去 / 下午两点去吧

### Turn 5

- 张伟: 好，到时候见！ (hǎo, dào shíhou jiàn!) "OK, see you then!"
- Task for the learner: Say goodbye.
- Hint on a reply that does not answer: Say goodbye with 再见.
- Reply (no key): model 再见！ (zàijiàn!) "Goodbye!"; needs: 见/再见
  - accepted: 再见！ / 明天见 / 好，再见 / 好，明天见 / 再见，明天见

## Studying Chinese (`RP-chinese-class`)

Task `T-study`: ask and answer about study: school, subjects, class times.

Setting: Your friend 王红 (Wáng Hóng) asks about your Chinese classes.

### Turn 1

- 王红: 你在哪儿学习汉语？ (nǐ zài nǎr xuéxí Hànyǔ?) "Where do you study Chinese?"
- Task for the learner: Say you study at a university (大学) or at a school (学校).
- Hint on a reply that does not answer: Say the place with 在: 我在大学学习汉语.
- Reply `university`: model 我在大学学习汉语。 (wǒ zài dàxué xuéxí Hànyǔ.) "I study Chinese at a university."; needs: 大学
  - accepted: 我在大学学习汉语。 / 在大学 / 大学 / 我在大学学习 / 在大学学习汉语
- Reply `school`: model 我在学校学习汉语。 (wǒ zài xuéxiào xuéxí Hànyǔ.) "I study Chinese at a school."; needs: 学校
  - accepted: 我在学校学习汉语。 / 在学校 / 学校 / 我在学校学习 / 在学校学习汉语

### Turn 2

- 王红: 你们几点上课？ (nǐmen jǐ diǎn shàngkè?) "What time do your classes start?"
- Task for the learner: Say a time: for example eight in the morning (上午八点).
- Hint on a reply that does not answer: Give a time with 点: 上午八点.
- Reply (no key): model 上午八点上课。 (shàngwǔ bā diǎn shàngkè.) "Classes start at eight in the morning."; needs: 点
  - accepted: 上午八点上课。 / 上午八点 / 八点 / 八点上课 / 我们上午八点上课 / 早上八点

### Turn 3

- 王红: 你们一个星期有几天课？ (nǐmen yī gè xīngqī yǒu jǐ tiān kè?) "How many days a week do you have classes?"
- Task for the learner: Say how many days: for example five (五天).
- Hint on a reply that does not answer: Give a number with 天: 五天.
- Reply (no key): model 五天。 (wǔ tiān.) "Five days."; needs: 天
  - accepted: 五天。 / 五天 / 有五天 / 我们有五天课 / 三天 / 有三天

### Turn 4

- 王红: 你喜欢学习汉语吗？ (nǐ xǐhuan xuéxí Hànyǔ ma?) "Do you like studying Chinese?"
- Task for the learner: Say whether you like studying Chinese.
- Hint on a reply that does not answer: Answer with 喜欢 or 不喜欢.
- Reply `no`: model 不太喜欢。 (bù tài xǐhuan.) "Not really."; needs: 不 喜欢
  - accepted: 不太喜欢。 / 不喜欢 / 我不喜欢 / 不太喜欢 / 我不太喜欢
- Reply `yes`: model 我很喜欢！ (wǒ hěn xǐhuan!) "I like it a lot!"; needs: 喜欢; avoid: 不
  - accepted: 我很喜欢！ / 很喜欢 / 喜欢 / 我喜欢学习汉语 / 我非常喜欢 / 我喜欢

### Turn 5

- 王红: 我也很喜欢！ (wǒ yě hěn xǐhuan!) "I like it a lot too!" *(after answer `yes`)*
- 王红: 我很喜欢汉语！ (wǒ hěn xǐhuan Hànyǔ!) "I like Chinese a lot!" *(after answer `no`)*
- 王红: 明天见！ (míngtiān jiàn!) "See you tomorrow!"
- Task for the learner: Say goodbye.
- Hint on a reply that does not answer: Say goodbye with 再见 or 明天见.
- Reply (no key): model 明天见！ (míngtiān jiàn!) "See you tomorrow!"; needs: 见/再见
  - accepted: 明天见！ / 再见！ / 明天见 / 好，再见 / 好，明天见 / 再见，明天见

## After class (`RP-after-class`)

Task `T-school`: ask and answer about school life and after-school activities.

Setting: Class is over. Your classmate 李明 (Lǐ Míng) talks to you.

### Turn 1

- 李明: 下课了！你下午做什么？ (xiàkè le! nǐ xiàwǔ zuò shénme?) "Class is over! What are you doing this afternoon?"
- Task for the learner: Say you are going home (回家) or to the bookshop (去书店).
- Hint on a reply that does not answer: Say where you go: 我回家.
- Reply `home`: model 我回家。 (wǒ huí jiā.) "I am going home."; needs: 家
  - accepted: 我回家。 / 回家 / 我要回家 / 我下午回家 / 我想回家
- Reply `bookshop`: model 我去书店。 (wǒ qù shūdiàn.) "I am going to the bookshop."; needs: 书店
  - accepted: 我去书店。 / 去书店 / 书店 / 我要去书店 / 我下午去书店 / 我想去书店

### Turn 2

- 李明: 你回家做什么？ (nǐ huí jiā zuò shénme?) "What will you do at home?" *(after answer `home`)*
- 李明: 你去书店买什么？ (nǐ qù shūdiàn mǎi shénme?) "What will you buy at the bookshop?" *(after answer `bookshop`)*
- Task for the learner: Answer him: say what you will do or buy there.
- Hint on a reply that does not answer: Say what you do (休息, 看电视) or what you buy (汉语书).
- Reply (no key) *(after answer `home`)*: model 我在家休息。 (wǒ zài jiā xiūxi.) "I rest at home."; needs: 休息/电视/做饭/睡觉/书
  - accepted: 我在家休息。 / 休息 / 我休息 / 看电视 / 我看电视 / 做饭 / 我做饭 / 睡觉 / 我睡觉
- Reply (no key) *(after answer `bookshop`)*: model 我买汉语书。 (wǒ mǎi Hànyǔ shū.) "I am buying a Chinese book."; needs: 书
  - accepted: 我买汉语书。 / 买书 / 买汉语书 / 我去买书 / 我想买一本汉语书 / 汉语书 / 我买书

### Turn 3

- 李明: 你明天上午有课吗？ (nǐ míngtiān shàngwǔ yǒu kè ma?) "Do you have classes tomorrow morning?"
- Task for the learner: Say whether you have classes tomorrow morning.
- Hint on a reply that does not answer: Answer with 有 or 没有.
- Reply `no`: model 没有。 (méiyǒu.) "No, I don't."; needs: 没/没有/不
  - accepted: 没有。 / 没有 / 没有课 / 明天上午没有课 / 我没有课
- Reply `yes`: model 有。 (yǒu.) "Yes, I do."; needs: 有; avoid: 没 没有 不
  - accepted: 有。 / 有 / 有课 / 明天上午有课 / 我有课

### Turn 4

- 李明: 太好了！明天上午我们去看电影吧！ (tài hǎo le! míngtiān shàngwǔ wǒmen qù kàn diànyǐng ba!) "Great! Let's go to the cinema tomorrow morning!" *(after answer `no`)*
- 李明: 好。明天下午我们去看电影吧！ (hǎo. míngtiān xiàwǔ wǒmen qù kàn diànyǐng ba!) "OK. Let's go to the cinema tomorrow afternoon!" *(after answer `yes`)*
- Task for the learner: Say OK (好), or that you are busy (我很忙).
- Hint on a reply that does not answer: Say 好, or 我很忙.
- Reply `busy`: model 对不起，我很忙。 (duìbuqǐ, wǒ hěn máng.) "Sorry, I am busy."; needs: 忙
  - accepted: 对不起，我很忙。 / 我很忙 / 对不起，我很忙 / 很忙 / 我明天很忙
- Reply `ok`: model 好！ (hǎo!) "OK!"; needs: 好/可以; avoid: 不
  - accepted: 好！ / 好 / 好的 / 可以 / 好，我们去吧

### Turn 5

- 李明: 好，明天见！ (hǎo, míngtiān jiàn!) "Good, see you tomorrow!" *(after answer `ok`)*
- 李明: 没关系，再见！ (méiguānxi, zàijiàn!) "Never mind, goodbye!" *(after answer `busy`)*
- Task for the learner: Say goodbye.
- Hint on a reply that does not answer: Say goodbye with 再见.
- Reply (no key): model 再见！ (zàijiàn!) "Goodbye!"; needs: 见/再见
  - accepted: 再见！ / 明天见 / 好，再见 / 好，明天见 / 再见，明天见

## What do you do? (`RP-jobs`)

Task `T-work`: ask and answer about work: job, hours, place, likes.

Setting: At a friend's dinner, 王红 (Wáng Hóng) asks about your work.

### Turn 1

- 王红: 你做什么工作？ (nǐ zuò shénme gōngzuò?) "What work do you do?"
- Task for the learner: Say you are a teacher (老师) or a doctor (医生).
- Hint on a reply that does not answer: Say your job with 是: 我是老师.
- Reply `teacher`: model 我是老师。 (wǒ shì lǎoshī.) "I am a teacher."; needs: 老师
  - accepted: 我是老师。 / 老师 / 我是一个老师 / 我是汉语老师 / 我做老师
- Reply `doctor`: model 我是医生。 (wǒ shì yīshēng.) "I am a doctor."; needs: 医生
  - accepted: 我是医生。 / 医生 / 我是一个医生 / 我做医生

### Turn 2

- 王红: 你在哪儿工作？ (nǐ zài nǎr gōngzuò?) "Where do you work?"
- Task for the learner: Say where you work: at a school (学校), a hospital (医院) or a company (公司).
- Hint on a reply that does not answer: Say the place with 在: 我在学校工作.
- Reply `school`: model 我在学校工作。 (wǒ zài xuéxiào gōngzuò.) "I work at a school."; needs: 学校
  - accepted: 我在学校工作。 / 在学校 / 学校 / 在学校工作 / 我在一个学校工作
- Reply `hospital`: model 我在医院工作。 (wǒ zài yīyuàn gōngzuò.) "I work at a hospital."; needs: 医院
  - accepted: 我在医院工作。 / 在医院 / 医院 / 在医院工作 / 我在一个医院工作
- Reply `company`: model 我在公司工作。 (wǒ zài gōngsī gōngzuò.) "I work at a company."; needs: 公司
  - accepted: 我在公司工作。 / 在公司 / 公司 / 在公司工作 / 我在一个公司工作

### Turn 3

- 王红: 你几点上班？ (nǐ jǐ diǎn shàngbān?) "What time do you start work?"
- Task for the learner: Say a time: for example eight (八点).
- Hint on a reply that does not answer: Give a time with 点: 我八点上班.
- Reply (no key): model 我八点上班。 (wǒ bā diǎn shàngbān.) "I start work at eight."; needs: 点
  - accepted: 我八点上班。 / 八点 / 八点上班 / 早上八点 / 上午八点 / 我早上八点上班

### Turn 4

- 王红: 你喜欢你的工作吗？ (nǐ xǐhuan nǐ de gōngzuò ma?) "Do you like your work?"
- Task for the learner: Say whether you like your work.
- Hint on a reply that does not answer: Answer with 喜欢 or 不喜欢.
- Reply `no`: model 不太喜欢。 (bù tài xǐhuan.) "Not really."; needs: 不 喜欢
  - accepted: 不太喜欢。 / 不喜欢 / 我不喜欢 / 不太喜欢 / 我不太喜欢
- Reply `yes`: model 我很喜欢。 (wǒ hěn xǐhuan.) "I like it a lot."; needs: 喜欢; avoid: 不
  - accepted: 我很喜欢。 / 很喜欢 / 喜欢 / 我喜欢 / 我非常喜欢 / 我很喜欢我的工作

### Turn 5

- 王红: 太好了！你的工作忙吗？ (tài hǎo le! nǐ de gōngzuò máng ma?) "Great! Is your work busy?" *(after answer `yes`)*
- 王红: 你的工作忙吗？ (nǐ de gōngzuò máng ma?) "Is your work busy?" *(after answer `no`)*
- Task for the learner: Say whether your work is busy.
- Hint on a reply that does not answer: Answer with 忙 or 不忙.
- Reply `calm`: model 不忙。 (bù máng.) "It is not busy."; needs: 不 忙
  - accepted: 不忙。 / 不忙 / 不太忙 / 工作不忙 / 我不忙
- Reply `busy`: model 很忙。 (hěn máng.) "It is very busy."; needs: 忙; avoid: 不
  - accepted: 很忙。 / 很忙 / 非常忙 / 对，很忙 / 太忙了 / 我很忙 / 工作很忙

### Ending

- 王红: 你要多休息！ (nǐ yào duō xiūxi!) "You need to rest more!" *(after answer `busy`)*
- 王红: 真好！ (zhēn hǎo!) "That's nice!" *(after answer `calm`)*

## Baozi or jiaozi? (`RP-baozi`)

Task `T-chinese-food`: ask and answer about traditional Chinese food and drink: baozi, jiaozi, noodles, tea.

Setting: You are at a restaurant (饭店) with your friend 王红 (Wáng Hóng).

### Turn 1

- 王红: 这儿的包子和饺子都很好吃。你想吃什么？ (zhèr de bāozi hé jiǎozi dōu hěn hǎochī. nǐ xiǎng chī shénme?) "The baozi and the dumplings here are both tasty. What would you like?"
- Task for the learner: Say what you want: baozi (包子) or dumplings (饺子).
- Hint on a reply that does not answer: Name the food: 我想吃包子.
- Reply `baozi`: model 我想吃包子。 (wǒ xiǎng chī bāozi.) "I would like baozi."; needs: 包子
  - accepted: 我想吃包子。 / 包子 / 我要包子 / 吃包子 / 想吃包子 / 我要吃包子
- Reply `jiaozi`: model 我想吃饺子。 (wǒ xiǎng chī jiǎozi.) "I would like dumplings."; needs: 饺子
  - accepted: 我想吃饺子。 / 饺子 / 我要饺子 / 吃饺子 / 想吃饺子 / 我要吃饺子

### Turn 2

- 王红: 好！你要几个包子？ (hǎo! nǐ yào jǐ gè bāozi?) "OK! How many baozi would you like?" *(after answer `baozi`)*
- 王红: 好！你要多少饺子？ (hǎo! nǐ yào duōshao jiǎozi?) "OK! How many dumplings would you like?" *(after answer `jiaozi`)*
- Task for the learner: Say how many: for example four (四个), or ten (十个).
- Hint on a reply that does not answer: Give a number with 个: 我要四个.
- Reply (no key): model 我要四个。 (wǒ yào sì gè.) "I would like four."; needs: 个
  - accepted: 我要四个。 / 四个 / 要四个 / 十个 / 我要十个 / 我要两个

### Turn 3

- 王红: 你喝茶吗？ (nǐ hē chá ma?) "Do you drink tea?"
- Task for the learner: Say yes, you drink tea; or say no, you drink water (水).
- Hint on a reply that does not answer: Answer with 喝 (yes), or 不喝 and 水.
- Reply `water`: model 不喝，我喝水。 (bù hē, wǒ hē shuǐ.) "No, I'll have water."; needs: 不/水
  - accepted: 不喝，我喝水。 / 不喝 / 我喝水 / 喝水 / 不，我要水 / 水 / 我要水
- Reply `tea`: model 喝，我喝茶。 (hē, wǒ hē chá.) "Yes, I'll have tea."; needs: 喝/茶/要/好; avoid: 不 水
  - accepted: 喝，我喝茶。 / 喝 / 我喝茶 / 喝茶 / 好 / 要 / 好，我喝茶 / 茶

### Turn 4

- 王红: 这儿的茶很好。 (zhèr de chá hěn hǎo.) "The tea here is good." *(after answer `tea`)*
- 王红: 好，给你水。 (hǎo, gěi nǐ shuǐ.) "OK, here is some water." *(after answer `water`)*
- 王红: 菜来了！你觉得怎么样？ (cài lái le! nǐ juéde zěnmeyàng?) "The food is here! What do you think?"
- Task for the learner: Say it is very tasty (很好吃), or not very tasty (不太好吃).
- Hint on a reply that does not answer: Use 好吃 (tasty): 很好吃.
- Reply `bad`: model 不太好吃。 (bù tài hǎochī.) "Not very tasty."; needs: 不 好吃
  - accepted: 不太好吃。 / 不好吃 / 不太好吃 / 我觉得不好吃
- Reply `good`: model 很好吃！ (hěn hǎochī!) "Very tasty!"; needs: 好吃; avoid: 不
  - accepted: 很好吃！ / 很好吃 / 非常好吃 / 太好吃了 / 好吃 / 真好吃 / 我觉得很好吃

### Turn 5

- 王红: 我们明天再来吧！ (wǒmen míngtiān zài lái ba!) "Let's come again tomorrow!" *(after answer `good`)*
- 王红: 没关系，明天我们去吃面条儿！ (méiguānxi, míngtiān wǒmen qù chī miàntiáor!) "Never mind, tomorrow we'll go and have noodles!" *(after answer `bad`)*
- Task for the learner: Say OK (好).
- Hint on a reply that does not answer: Say 好 or 可以.
- Reply (no key): model 好！ (hǎo!) "OK!"; needs: 好/可以; avoid: 不
  - accepted: 好！ / 好 / 好的 / 可以 / 好，明天见

## Names before a place (TODO-6984, 2026-12-08)

The slot grader used to refuse every name right after 去, so an answer in the learner's own words such as 我去李明家
(wǒ qù Lǐ Míng jiā, "I am going to Li Ming's home") was graded wrong. It now judges a name followed by a place word as
that place: 去 李明 家 is judged as 去 家. A name can also be marked as a place in the course data
(`~北京:běijīng:place`), and then 我去北京 (wǒ qù Běijīng, "I am going to Beijing") is right. A person's name alone
after 去 is still refused. Please check that these verdicts are right:

- 我去李明家。 "I am going to Li Ming's home." (now right, for example in `RP-after-class` turn 1)
- 我在王家吃饭。 "I eat at the Wangs' home." (now not refused)
- 我去北京。 "I am going to Beijing." (right once 北京 is written as a place name; no course line uses that yet)
- 我去李明。 (still wrong: a person cannot follow 去 without a place)

## A name after a place (TODO-7021, 2026-12-08)

The slot grader accepted a person's name right after a place word, so 我去家李明 met the reply `home` of `RP-after-class`
turn 1 and was graded "Good". A name right after a place word is now refused, with the reason "A name goes before the
place it owns, like 李明 家, not after it." Please check that these verdicts and the example in the reason are right:

- 我去家李明。 (now wrong: the name belongs before 家)
- 我回家李明。 / 我在学校李明。 (now wrong for the same reason)
- 我去李明家。 "I am going to Li Ming's home." (still right)
- 我回家。 "I am going home." (still right)
