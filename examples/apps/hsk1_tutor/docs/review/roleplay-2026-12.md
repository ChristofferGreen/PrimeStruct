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
