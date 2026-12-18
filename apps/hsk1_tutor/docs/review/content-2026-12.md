# New course content of December 2026 (worker sbs-a), for a native reader

Every Chinese line added or changed by sbs-a in December 2026, in one place, with its English gloss. None of it has been
read by a native speaker; TODO-6888 (native review of the 2026-12-07 content) covers it. Mark a line wrong by quoting it
in that leaf or by editing the course file named in its section.

## 0. A doubtful line replaced (course/groups.json, group very-also-all)

| Before | After | Gloss |
| --- | --- | --- |
| 你们都是真好朋友！ | 你们都是好朋友！ | You are all good friends! |

真 stacked inside the noun phrase (真好朋友) reads oddly; the plain line keeps the group's 都 point.

## 1. TODO-6966: assessment scenarios SC3 and SC4, early-group medium lines

### Scenario SC3 (course/items_reading.json, lesson 23)

- SC3-a (read, choose): 今天下午我有事。明天上午十一点在饭店，好吗？ (I am busy this afternoon. Tomorrow at eleven in
  the morning at the restaurant, OK?) Question: When do you meet? Options: today at eleven in the morning / **tomorrow at
  eleven in the morning** / today at eleven in the afternoon / tomorrow at eleven in the afternoon.
- SC3-b (type): ask your friend where the restaurant is. Accepted: 饭店在哪儿 | 请问饭店在哪儿 | 饭店在哪儿呢 | 饭店在哪里 |
  请问饭店在哪里 | 那个饭店在哪儿 (Where is the restaurant?)
- SC3-c (type, rubric over time and place): reply tomorrow at eleven in the morning, at the restaurant. Accepted:
  明天上午十一点在饭店 | 明天上午十一点我在饭店 | 我明天上午十一点在饭店 | 我们明天上午十一点在饭店 |
  明天上午十一点我们在饭店 | 好，明天上午十一点在饭店

### Scenario SC4 (course/items_reading.json, lesson 23)

- SC4-a (read, choose): 我今天要工作，不去电影院了。星期六下午两点在电影院，好吗？ (I have to work today, so I am not
  going to the cinema. Saturday at two in the afternoon at the cinema, OK?) Question: When is the new plan? Options:
  today at two in the afternoon / Saturday at two in the morning / **Saturday at two in the afternoon** / today at two in
  the morning.
- SC4-b (type): ask your friend where the cinema is. Accepted: 电影院在哪儿 | 请问电影院在哪儿 | 电影院在哪儿呢 |
  电影院在哪里 | 请问电影院在哪里 | 那个电影院在哪儿 (Where is the cinema?)
- SC4-c (type, rubric): reply Saturday at two in the afternoon, at the cinema. Accepted: 星期六下午两点在电影院 |
  星期六下午两点我在电影院 | 我星期六下午两点在电影院 | 我们星期六下午两点在电影院 | 星期六下午两点我们在电影院 |
  好，星期六下午两点在电影院

### Medium-band lines in group greetings (course/groups.json; borrows 是 很 也 吗 先生)

| Line | Gloss |
| --- | --- |
| 你好！我很高兴认识你们。 | Hello! I am very glad to meet you all. |
| 谢谢！我们也很高兴认识你们。 | Thank you! We are also very glad to meet you all. |
| 你好！请问，你认识他们吗？ | Hello! Excuse me, do you know them? |
| 喂，你好！请问你是王先生吗？ | Hello (on the phone)! Excuse me, are you Mr. Wang? |

### Medium-band lines in group people (course/groups.json; borrows 的 吗)

| Line | Gloss |
| --- | --- |
| 王先生是我朋友的老师。 | Mr. Wang is my friend's teacher. |
| 李女士不是我们的老师。 | Ms. Li is not our teacher. |
| 您是不是王先生？ | Are you Mr. Wang? |
| 你是我们的老师吗？ | Are you our teacher? |
| 小朋友，你是不是学生？ | Little one, are you a student? |
| 我的同学不是医生。 | My classmate is not a doctor. |

Points to judge first: 今天下午我有事 as the reason in SC3-a; 不去电影院了 followed by a meeting at the cinema in SC4-a
(the friend drops today's visit and proposes Saturday); 请问你是王先生吗 on the phone, where 请问是王先生吗 may be more
usual.

## 2. TODO-6952: templates, difficulty-4 checks, item fixes and picture fillers

### New slot templates (course/templates.json)

Each template gives its frame, its English, and every fill the slot rules call right.

- T-pronoun-at-home: `[pronoun] 在 家` = {who 1} {be} at home. (short; A person word says where someone is: at home.)
  Fills: 我在家 (I am at home) | 你在家 (You are at home) | 他在家 (He is at home) | 她在家 (She is at home) | 我们在家 (We are at home) | 你们在家 (You are at home) | 他们在家 (They are at home) | 大家在家 (Everyone is at home) | 您在家 (You are at home) | 她们在家 (They are at home)
- T-like-animal: `[pronoun] 喜欢 [animal]` = {who 1} like{s} {2}s. (short; 喜欢 with an animal: cats or dogs in general, so the English is plural.)
  Fills: 我喜欢猫 (I like cats) | 我喜欢狗 (I like dogs) | 你喜欢猫 (You like cats) | 你喜欢狗 (You like dogs) | 他喜欢猫 (He likes cats) | 他喜欢狗 (He likes dogs) | 她喜欢猫 (She likes cats) | 她喜欢狗 (She likes dogs) | 我们喜欢猫 (We like cats) | 我们喜欢狗 (We like dogs) | 你们喜欢猫 (You like cats) | 你们喜欢狗 (You like dogs) | 他们喜欢猫 (They like cats) | 他们喜欢狗 (They like dogs) | 大家喜欢猫 (Everyone likes cats) | 大家喜欢狗 (Everyone likes dogs) | 您喜欢猫 (You like cats) | 您喜欢狗 (You like dogs) | 她们喜欢猫 (They like cats) | 她们喜欢狗 (They like dogs)
- T-not-know-person: `[pronoun] 不 认识 [老师/医生/同学]` = {who 1} {do} not know {who 2}. (short; 认识 is knowing a person; 不 comes before it.)
  Fills: 我不认识老师 (I do not know the teacher) | 我不认识医生 (I do not know the doctor) | 我不认识同学 (I do not know the classmate) | 你不认识老师 (You do not know the teacher) | 你不认识医生 (You do not know the doctor) | 你不认识同学 (You do not know the classmate) | 他不认识老师 (He does not know the teacher) | 他不认识医生 (He does not know the doctor) | 他不认识同学 (He does not know the classmate) | 她不认识老师 (She does not know the teacher) | 她不认识医生 (She does not know the doctor) | 她不认识同学 (She does not know the classmate) | 我们不认识老师 (We do not know the teacher) | 我们不认识医生 (We do not know the doctor) | 我们不认识同学 (We do not know the classmate) | 你们不认识老师 (You do not know the teacher) | 你们不认识医生 (You do not know the doctor) | 你们不认识同学 (You do not know the classmate) | 他们不认识老师 (They do not know the teacher) | 他们不认识医生 (They do not know the doctor) | 他们不认识同学 (They do not know the classmate) | 大家不认识老师 (Everyone does not know the teacher) | 大家不认识医生 (Everyone does not know the doctor) | 大家不认识同学 (Everyone does not know the classmate) | 您不认识老师 (You do not know the teacher) | 您不认识医生 (You do not know the doctor) | 您不认识同学 (You do not know the classmate) | 她们不认识老师 (They do not know the teacher) | 她们不认识医生 (They do not know the doctor) | 她们不认识同学 (They do not know the classmate)
- T-rested-minutes: `[pronoun] 休息 了 十 [measure]` = {who 1} rested for ten {2}s. (short; How long: the time (十分钟) comes after the verb with 了.)
  Fills: 我休息了十分钟 (I rested for ten minutes) | 你休息了十分钟 (You rested for ten minutes) | 他休息了十分钟 (He rested for ten minutes) | 她休息了十分钟 (She rested for ten minutes) | 我们休息了十分钟 (We rested for ten minutes) | 你们休息了十分钟 (You rested for ten minutes) | 他们休息了十分钟 (They rested for ten minutes) | 大家休息了十分钟 (Everyone rested for ten minutes) | 您休息了十分钟 (You rested for ten minutes) | 她们休息了十分钟 (They rested for ten minutes)
- T-age-this-year: `我 的 [弟弟/妹妹/儿子/女儿] 今年 八 [measure]` = My {1} is eight {2} this year. (medium; Age takes no 是: the number with 岁 follows the person.)
  Fills: 我的弟弟今年八岁 (My younger brother is eight years of age this year) | 我的妹妹今年八岁 (My younger sister is eight years of age this year) | 我的儿子今年八岁 (My son is eight years of age this year) | 我的女儿今年八岁 (My daughter is eight years of age this year)
- T-lived-for: `我 在 中国 住 了 一 [measure]` = I lived in China for {a 1}. (medium; How long someone stayed: 一天, 一年, 一星期 after 住了.)
  Fills: 我在中国住了一星期 (I lived in China for a week) | 我在中国住了一年 (I lived in China for a year) | 我在中国住了一天 (I lived in China for a day)
- T-thing-at-place: `[object] 在 [家/学校/公司]` = The {1} is at {the 2}. (short; A thing and where it is.)
  Fills: 书在家 (The book is at home) | 书在学校 (The book is at school) | 书在公司 (The book is at the company) | 杯子在家 (The cup is at home) | 杯子在学校 (The cup is at school) | 杯子在公司 (The cup is at the company) | 桌子在家 (The table is at home) | 桌子在学校 (The table is at school) | 桌子在公司 (The table is at the company) | 椅子在家 (The chair is at home) | 椅子在学校 (The chair is at school) | 椅子在公司 (The chair is at the company) | 电脑在家 (The computer is at home) | 电脑在学校 (The computer is at school) | 电脑在公司 (The computer is at the company) | 电视在家 (The television is at home) | 电视在学校 (The television is at school) | 电视在公司 (The television is at the company) | 手机在家 (The mobile phone is at home) | 手机在学校 (The mobile phone is at school) | 手机在公司 (The mobile phone is at the company)
- T-this-is-my-thing: `这 是 我 的 [object]` = This is my {1}. (short; 这 points at a thing near the speaker; 的 says whose it is.)
  Fills: 这是我的书 (This is my book) | 这是我的杯子 (This is my cup) | 这是我的桌子 (This is my table) | 这是我的椅子 (This is my chair) | 这是我的电脑 (This is my computer) | 这是我的电视 (This is my television) | 这是我的手机 (This is my mobile phone)
- T-we-also-like-tea: `[我们/他们/她们] [adverb] 喜欢 喝 茶` = {who 1} {2} like tea. (short; 也, 都 and 还 stand before the verb.)
  Fills: 我们都喜欢喝茶 (We all like tea) | 我们也喜欢喝茶 (We also like tea) | 我们还喜欢喝茶 (We still like tea) | 他们都喜欢喝茶 (They all like tea) | 他们也喜欢喝茶 (They also like tea) | 他们还喜欢喝茶 (They still like tea) | 她们都喜欢喝茶 (They all like tea) | 她们也喜欢喝茶 (They also like tea) | 她们还喜欢喝茶 (They still like tea)
- T-cold-today: `今天 [adverb] [冷/热]` = It is {1} {2} today. (short; A describing word needs a degree word such as 很 or 太 before it.)
  Fills: 今天很冷 (It is very cold today) | 今天很热 (It is very hot today) | 今天太冷 (It is too cold today) | 今天太热 (It is too hot today)
- T-buy-food: `[pronoun] 买 [food]` = {who 1} buy{s} {a 2}. (short; 买 with a food.)
  Fills: 我买米饭 (I buy cooked rice) | 我买苹果 (I buy an apple) | 我买包子 (I buy a steamed stuffed bun) | 我买鸡蛋 (I buy an egg) | 我买饺子 (I buy a dumpling) | 我买面包 (I buy bread) | 我买面条儿 (I buy noodles) | 我买水果 (I buy fruit) | 你买米饭 (You buy cooked rice) | 你买苹果 (You buy an apple) | 你买包子 (You buy a steamed stuffed bun) | 你买鸡蛋 (You buy an egg) | 你买饺子 (You buy a dumpling) | 你买面包 (You buy bread) | 你买面条儿 (You buy noodles) | 你买水果 (You buy fruit) | 他买米饭 (He buys cooked rice) | 他买苹果 (He buys an apple) | 他买包子 (He buys a steamed stuffed bun) | 他买鸡蛋 (He buys an egg) | 他买饺子 (He buys a dumpling) | 他买面包 (He buys bread) | 他买面条儿 (He buys noodles) | 他买水果 (He buys fruit) | 她买米饭 (She buys cooked rice) | 她买苹果 (She buys an apple) | 她买包子 (She buys a steamed stuffed bun) | 她买鸡蛋 (She buys an egg) | 她买饺子 (She buys a dumpling) | 她买面包 (She buys bread) | 她买面条儿 (She buys noodles) | 她买水果 (She buys fruit) | 我们买米饭 (We buy cooked rice) | 我们买苹果 (We buy an apple) | 我们买包子 (We buy a steamed stuffed bun) | 我们买鸡蛋 (We buy an egg) | 我们买饺子 (We buy a dumpling) | 我们买面包 (We buy bread) | 我们买面条儿 (We buy noodles) | 我们买水果 (We buy fruit) | 你们买米饭 (You buy cooked rice) | 你们买苹果 (You buy an apple) | 你们买包子 (You buy a steamed stuffed bun) | 你们买鸡蛋 (You buy an egg) | 你们买饺子 (You buy a dumpling) | 你们买面包 (You buy bread) | 你们买面条儿 (You buy noodles) | 你们买水果 (You buy fruit) | 他们买米饭 (They buy cooked rice) | 他们买苹果 (They buy an apple) | 他们买包子 (They buy a steamed stuffed bun) | 他们买鸡蛋 (They buy an egg) | 他们买饺子 (They buy a dumpling) | 他们买面包 (They buy bread) | 他们买面条儿 (They buy noodles) | 他们买水果 (They buy fruit) | 大家买米饭 (Everyone buys cooked rice) | 大家买苹果 (Everyone buys an apple) | 大家买包子 (Everyone buys a steamed stuffed bun) | 大家买鸡蛋 (Everyone buys an egg) | 大家买饺子 (Everyone buys a dumpling) | 大家买面包 (Everyone buys bread) | 大家买面条儿 (Everyone buys noodles) | 大家买水果 (Everyone buys fruit) | 您买米饭 (You buy cooked rice) | 您买苹果 (You buy an apple) | 您买包子 (You buy a steamed stuffed bun) | 您买鸡蛋 (You buy an egg) | 您买饺子 (You buy a dumpling) | 您买面包 (You buy bread) | 您买面条儿 (You buy noodles) | 您买水果 (You buy fruit) | 她们买米饭 (They buy cooked rice) | 她们买苹果 (They buy an apple) | 她们买包子 (They buy a steamed stuffed bun) | 她们买鸡蛋 (They buy an egg) | 她们买饺子 (They buy a dumpling) | 她们买面包 (They buy bread) | 她们买面条儿 (They buy noodles) | 她们买水果 (They buy fruit)
- T-on-the-chair: `[书/手机/杯子] 在 椅子 [locative]` = The {1} is {2} the chair. (short; Where a thing is: 在, the chair, then the place word (上 on, 下 under).)
  Fills: 书在椅子上 (The book is on the chair) | 书在椅子下 (The book is under the chair) | 手机在椅子上 (The mobile phone is on the chair) | 手机在椅子下 (The mobile phone is under the chair) | 杯子在椅子上 (The cup is on the chair) | 杯子在椅子下 (The cup is under the chair)
- T-in-or-outside: `[pronoun] 在 [学校/商店/医院] [locative]` = {who 1} {be} {3} {the 2}. (short; 里 is inside a place and 外边 outside it.)
  Fills: 我在学校里 (I am in school) | 我在学校外边 (I am outside school) | 我在商店里 (I am in the shop) | 我在商店外边 (I am outside the shop) | 我在医院里 (I am in the hospital) | 我在医院外边 (I am outside the hospital) | 你在学校里 (You are in school) | 你在学校外边 (You are outside school) | 你在商店里 (You are in the shop) | 你在商店外边 (You are outside the shop) | 你在医院里 (You are in the hospital) | 你在医院外边 (You are outside the hospital) | 他在学校里 (He is in school) | 他在学校外边 (He is outside school) | 他在商店里 (He is in the shop) | 他在商店外边 (He is outside the shop) | 他在医院里 (He is in the hospital) | 他在医院外边 (He is outside the hospital) | 她在学校里 (She is in school) | 她在学校外边 (She is outside school) | 她在商店里 (She is in the shop) | 她在商店外边 (She is outside the shop) | 她在医院里 (She is in the hospital) | 她在医院外边 (She is outside the hospital) | 我们在学校里 (We are in school) | 我们在学校外边 (We are outside school) | 我们在商店里 (We are in the shop) | 我们在商店外边 (We are outside the shop) | 我们在医院里 (We are in the hospital) | 我们在医院外边 (We are outside the hospital) | 你们在学校里 (You are in school) | 你们在学校外边 (You are outside school) | 你们在商店里 (You are in the shop) | 你们在商店外边 (You are outside the shop) | 你们在医院里 (You are in the hospital) | 你们在医院外边 (You are outside the hospital) | 他们在学校里 (They are in school) | 他们在学校外边 (They are outside school) | 他们在商店里 (They are in the shop) | 他们在商店外边 (They are outside the shop) | 他们在医院里 (They are in the hospital) | 他们在医院外边 (They are outside the hospital) | 大家在学校里 (Everyone is in school) | 大家在学校外边 (Everyone is outside school) | 大家在商店里 (Everyone is in the shop) | 大家在商店外边 (Everyone is outside the shop) | 大家在医院里 (Everyone is in the hospital) | 大家在医院外边 (Everyone is outside the hospital) | 您在学校里 (You are in school) | 您在学校外边 (You are outside school) | 您在商店里 (You are in the shop) | 您在商店外边 (You are outside the shop) | 您在医院里 (You are in the hospital) | 您在医院外边 (You are outside the hospital) | 她们在学校里 (They are in school) | 她们在学校外边 (They are outside school) | 她们在商店里 (They are in the shop) | 她们在商店外边 (They are outside the shop) | 她们在医院里 (They are in the hospital) | 她们在医院外边 (They are outside the hospital)
- T-not-know-where: `[我/我们/他们] 不 知道 他 在 [question]` = {who 1} {do} not know {2} he is. (medium; A where question inside a sentence keeps 哪儿 in place.)
  Fills: 我不知道他在哪儿 (I do not know where he is) | 我不知道他在哪里 (I do not know where he is) | 我们不知道他在哪儿 (We do not know where he is) | 我们不知道他在哪里 (We do not know where he is) | 他们不知道他在哪儿 (They do not know where he is) | 他们不知道他在哪里 (They do not know where he is)
- T-not-know-name: `[我/我们/他们] 不 知道 他 叫 [question]` = {who 1} {do} not know {2} he is called. (medium; 叫什么 asks for a name; it stays in place inside a sentence.)
  Fills: 我不知道他叫什么 (I do not know what he is called) | 我们不知道他叫什么 (We do not know what he is called) | 他们不知道他叫什么 (They do not know what he is called)
- T-teacher-says: `[老师/朋友/同学] 对 我 说 [expression]` = The {1} says {2} to me. (short; 对 with a person: who the words are said to.)
  Fills: 老师对我说你好 (The teacher says hello to me) | 老师对我说谢谢 (The teacher says thank you to me) | 老师对我说不客气 (The teacher says you are welcome to me) | 老师对我说对不起 (The teacher says sorry to me) | 老师对我说再见 (The teacher says goodbye to me) | 朋友对我说你好 (The friend says hello to me) | 朋友对我说谢谢 (The friend says thank you to me) | 朋友对我说不客气 (The friend says you are welcome to me) | 朋友对我说对不起 (The friend says sorry to me) | 朋友对我说再见 (The friend says goodbye to me) | 同学对我说你好 (The classmate says hello to me) | 同学对我说谢谢 (The classmate says thank you to me) | 同学对我说不客气 (The classmate says you are welcome to me) | 同学对我说对不起 (The classmate says sorry to me) | 同学对我说再见 (The classmate says goodbye to me)
- T-say-to-teacher: `[pronoun] 和 老师 说 [expression]` = {who 1} say{s} {2} to the teacher. (short; 和老师说再见: say goodbye to the teacher.)
  Fills: 我和老师说你好 (I say hello to the teacher) | 我和老师说谢谢 (I say thank you to the teacher) | 我和老师说再见 (I say goodbye to the teacher) | 你和老师说你好 (You say hello to the teacher) | 你和老师说谢谢 (You say thank you to the teacher) | 你和老师说再见 (You say goodbye to the teacher) | 他和老师说你好 (He says hello to the teacher) | 他和老师说谢谢 (He says thank you to the teacher) | 他和老师说再见 (He says goodbye to the teacher) | 她和老师说你好 (She says hello to the teacher) | 她和老师说谢谢 (She says thank you to the teacher) | 她和老师说再见 (She says goodbye to the teacher) | 我们和老师说你好 (We say hello to the teacher) | 我们和老师说谢谢 (We say thank you to the teacher) | 我们和老师说再见 (We say goodbye to the teacher) | 你们和老师说你好 (You say hello to the teacher) | 你们和老师说谢谢 (You say thank you to the teacher) | 你们和老师说再见 (You say goodbye to the teacher) | 他们和老师说你好 (They say hello to the teacher) | 他们和老师说谢谢 (They say thank you to the teacher) | 他们和老师说再见 (They say goodbye to the teacher) | 大家和老师说你好 (Everyone says hello to the teacher) | 大家和老师说谢谢 (Everyone says thank you to the teacher) | 大家和老师说再见 (Everyone says goodbye to the teacher) | 您和老师说你好 (You say hello to the teacher) | 您和老师说谢谢 (You say thank you to the teacher) | 您和老师说再见 (You say goodbye to the teacher) | 她们和老师说你好 (They say hello to the teacher) | 她们和老师说谢谢 (They say thank you to the teacher) | 她们和老师说再见 (They say goodbye to the teacher)
- T-bought-some: `[pronoun] 买 了 [quantity] [水果/面包/茶]` = {who 1} bought {2} {3}. (short; 一些 and 一点儿 before a food that is not counted.)
  Fills: 我买了一点儿水果 (I bought a little fruit) | 我买了一点儿面包 (I bought a little bread) | 我买了一点儿茶 (I bought a little tea) | 你买了一点儿水果 (You bought a little fruit) | 你买了一点儿面包 (You bought a little bread) | 你买了一点儿茶 (You bought a little tea) | 他买了一点儿水果 (He bought a little fruit) | 他买了一点儿面包 (He bought a little bread) | 他买了一点儿茶 (He bought a little tea) | 她买了一点儿水果 (She bought a little fruit) | 她买了一点儿面包 (She bought a little bread) | 她买了一点儿茶 (She bought a little tea) | 我们买了一点儿水果 (We bought a little fruit) | 我们买了一点儿面包 (We bought a little bread) | 我们买了一点儿茶 (We bought a little tea) | 你们买了一点儿水果 (You bought a little fruit) | 你们买了一点儿面包 (You bought a little bread) | 你们买了一点儿茶 (You bought a little tea) | 他们买了一点儿水果 (They bought a little fruit) | 他们买了一点儿面包 (They bought a little bread) | 他们买了一点儿茶 (They bought a little tea) | 大家买了一点儿水果 (Everyone bought a little fruit) | 大家买了一点儿面包 (Everyone bought a little bread) | 大家买了一点儿茶 (Everyone bought a little tea) | 您买了一点儿水果 (You bought a little fruit) | 您买了一点儿面包 (You bought a little bread) | 您买了一点儿茶 (You bought a little tea) | 她们买了一点儿水果 (They bought a little fruit) | 她们买了一点儿面包 (They bought a little bread) | 她们买了一点儿茶 (They bought a little tea)
- T-have-some-money: `[pronoun] 有 [quantity] 钱` = {who 1} {have} {2} money. (short; Some money: 一些 or 有些 before 钱.)
  Fills: 我有一些钱 (I have some money) | 你有一些钱 (You have some money) | 他有一些钱 (He has some money) | 她有一些钱 (She has some money) | 我们有一些钱 (We have some money) | 你们有一些钱 (You have some money) | 他们有一些钱 (They have some money) | 大家有一些钱 (Everyone has some money) | 您有一些钱 (You have some money) | 她们有一些钱 (They have some money)
- T-have-a-question: `[pronoun] 有 一 个 [abstract]` = {who 1} {have} a {2}. (short; 我有一个问题: a question is counted with 个.)
  Fills: 我有一个问题 (I have a question) | 你有一个问题 (You have a question) | 他有一个问题 (He has a question) | 她有一个问题 (She has a question) | 我们有一个问题 (We have a question) | 你们有一个问题 (You have a question) | 他们有一个问题 (They have a question) | 大家有一个问题 (Everyone has a question) | 您有一个问题 (You have a question) | 她们有一个问题 (They have a question)
- T-like-weather: `[pronoun] 喜欢 [abstract]` = {who 1} like{s} {2}. (short; 喜欢 with snow or rain.)
  Fills: 我喜欢雪 (I like snow) | 我喜欢雨 (I like rain) | 你喜欢雪 (You like snow) | 你喜欢雨 (You like rain) | 他喜欢雪 (He likes snow) | 他喜欢雨 (He likes rain) | 她喜欢雪 (She likes snow) | 她喜欢雨 (She likes rain) | 我们喜欢雪 (We like snow) | 我们喜欢雨 (We like rain) | 你们喜欢雪 (You like snow) | 你们喜欢雨 (You like rain) | 他们喜欢雪 (They like snow) | 他们喜欢雨 (They like rain) | 大家喜欢雪 (Everyone likes snow) | 大家喜欢雨 (Everyone likes rain) | 您喜欢雪 (You like snow) | 您喜欢雨 (You like rain) | 她们喜欢雪 (They like snow) | 她们喜欢雨 (They like rain)
- T-can-speak: `[pronoun] [modal] 说 汉语` = {who 1} {2} speak Chinese. (short; 会, 能 and 可以 stand before the verb.)
  Fills: 我会说汉语 (I can speak Chinese) | 我能说汉语 (I can speak Chinese) | 我可以说汉语 (I may speak Chinese) | 你会说汉语 (You can speak Chinese) | 你能说汉语 (You can speak Chinese) | 你可以说汉语 (You may speak Chinese) | 他会说汉语 (He can speak Chinese) | 他能说汉语 (He can speak Chinese) | 他可以说汉语 (He may speak Chinese) | 她会说汉语 (She can speak Chinese) | 她能说汉语 (She can speak Chinese) | 她可以说汉语 (She may speak Chinese) | 我们会说汉语 (We can speak Chinese) | 我们能说汉语 (We can speak Chinese) | 我们可以说汉语 (We may speak Chinese) | 你们会说汉语 (You can speak Chinese) | 你们能说汉语 (You can speak Chinese) | 你们可以说汉语 (You may speak Chinese) | 他们会说汉语 (They can speak Chinese) | 他们能说汉语 (They can speak Chinese) | 他们可以说汉语 (They may speak Chinese) | 大家会说汉语 (Everyone can speak Chinese) | 大家能说汉语 (Everyone can speak Chinese) | 大家可以说汉语 (Everyone may speak Chinese) | 您会说汉语 (You can speak Chinese) | 您能说汉语 (You can speak Chinese) | 您可以说汉语 (You may speak Chinese) | 她们会说汉语 (They can speak Chinese) | 她们能说汉语 (They can speak Chinese) | 她们可以说汉语 (They may speak Chinese)
- T-can-drive: `[pronoun] [modal] 开车` = {who 1} {2} drive a car. (short; 会开车: a learned skill; 能 and 可以 for being able or allowed.)
  Fills: 我会开车 (I can drive a car) | 我能开车 (I can drive a car) | 我可以开车 (I may drive a car) | 你会开车 (You can drive a car) | 你能开车 (You can drive a car) | 你可以开车 (You may drive a car) | 他会开车 (He can drive a car) | 他能开车 (He can drive a car) | 他可以开车 (He may drive a car) | 她会开车 (She can drive a car) | 她能开车 (She can drive a car) | 她可以开车 (She may drive a car) | 我们会开车 (We can drive a car) | 我们能开车 (We can drive a car) | 我们可以开车 (We may drive a car) | 你们会开车 (You can drive a car) | 你们能开车 (You can drive a car) | 你们可以开车 (You may drive a car) | 他们会开车 (They can drive a car) | 他们能开车 (They can drive a car) | 他们可以开车 (They may drive a car) | 大家会开车 (Everyone can drive a car) | 大家能开车 (Everyone can drive a car) | 大家可以开车 (Everyone may drive a car) | 您会开车 (You can drive a car) | 您能开车 (You can drive a car) | 您可以开车 (You may drive a car) | 她们会开车 (They can drive a car) | 她们能开车 (They can drive a car) | 她们可以开车 (They may drive a car)
- T-like-this-media: `[pronoun] 喜欢 这个 [media]` = {who 1} like{s} this {2}. (short; 这个 before a film or a television; a book takes 本 and a song 首, so they are left out.)
  Fills: 我喜欢这个电视 (I like this television) | 我喜欢这个电影 (I like this film) | 你喜欢这个电视 (You like this television) | 你喜欢这个电影 (You like this film) | 他喜欢这个电视 (He likes this television) | 他喜欢这个电影 (He likes this film) | 她喜欢这个电视 (She likes this television) | 她喜欢这个电影 (She likes this film) | 我们喜欢这个电视 (We like this television) | 我们喜欢这个电影 (We like this film) | 你们喜欢这个电视 (You like this television) | 你们喜欢这个电影 (You like this film) | 他们喜欢这个电视 (They like this television) | 他们喜欢这个电影 (They like this film) | 大家喜欢这个电视 (Everyone likes this television) | 大家喜欢这个电影 (Everyone likes this film) | 您喜欢这个电视 (You like this television) | 您喜欢这个电影 (You like this film) | 她们喜欢这个电视 (They like this television) | 她们喜欢这个电影 (They like this film)
- T-want-to-see: `[pronoun] 想 看 [media]` = {who 1} want{s} to see {a 2}. (short; 想看电影: to want to see a film.)
  Fills: 我想看电影 (I want to see a film) | 你想看电影 (You want to see a film) | 他想看电影 (He wants to see a film) | 她想看电影 (She wants to see a film) | 我们想看电影 (We want to see a film) | 你们想看电影 (You want to see a film) | 他们想看电影 (They want to see a film) | 大家想看电影 (Everyone wants to see a film) | 您想看电影 (You want to see a film) | 她们想看电影 (They want to see a film)
- T-ride-to-place: `[pronoun] 坐 [vehicle] 去 [学校/公司/医院/饭店]` = {who 1} take{s} {a 2} to {the 3}. (short; How someone goes: 坐 with the vehicle, then 去 with the place.)
  Fills: 我坐出租车去学校 (I take a taxi to school) | 我坐出租车去公司 (I take a taxi to the company) | 我坐出租车去医院 (I take a taxi to the hospital) | 我坐出租车去饭店 (I take a taxi to the restaurant) | 你坐出租车去学校 (You take a taxi to school) | 你坐出租车去公司 (You take a taxi to the company) | 你坐出租车去医院 (You take a taxi to the hospital) | 你坐出租车去饭店 (You take a taxi to the restaurant) | 他坐出租车去学校 (He takes a taxi to school) | 他坐出租车去公司 (He takes a taxi to the company) | 他坐出租车去医院 (He takes a taxi to the hospital) | 他坐出租车去饭店 (He takes a taxi to the restaurant) | 她坐出租车去学校 (She takes a taxi to school) | 她坐出租车去公司 (She takes a taxi to the company) | 她坐出租车去医院 (She takes a taxi to the hospital) | 她坐出租车去饭店 (She takes a taxi to the restaurant) | 我们坐出租车去学校 (We take a taxi to school) | 我们坐出租车去公司 (We take a taxi to the company) | 我们坐出租车去医院 (We take a taxi to the hospital) | 我们坐出租车去饭店 (We take a taxi to the restaurant) | 你们坐出租车去学校 (You take a taxi to school) | 你们坐出租车去公司 (You take a taxi to the company) | 你们坐出租车去医院 (You take a taxi to the hospital) | 你们坐出租车去饭店 (You take a taxi to the restaurant) | 他们坐出租车去学校 (They take a taxi to school) | 他们坐出租车去公司 (They take a taxi to the company) | 他们坐出租车去医院 (They take a taxi to the hospital) | 他们坐出租车去饭店 (They take a taxi to the restaurant) | 大家坐出租车去学校 (Everyone takes a taxi to school) | 大家坐出租车去公司 (Everyone takes a taxi to the company) | 大家坐出租车去医院 (Everyone takes a taxi to the hospital) | 大家坐出租车去饭店 (Everyone takes a taxi to the restaurant) | 您坐出租车去学校 (You take a taxi to school) | 您坐出租车去公司 (You take a taxi to the company) | 您坐出租车去医院 (You take a taxi to the hospital) | 您坐出租车去饭店 (You take a taxi to the restaurant) | 她们坐出租车去学校 (They take a taxi to school) | 她们坐出租车去公司 (They take a taxi to the company) | 她们坐出租车去医院 (They take a taxi to the hospital) | 她们坐出租车去饭店 (They take a taxi to the restaurant)
- T-vehicle-comes: `[vehicle] 来 了` = The {1} has come. (short; 来了: it is here now.)
  Fills: 出租车来了 (The taxi has come) | 飞机来了 (The aeroplane has come) | 火车来了 (The train has come)
- T-learn-language: `[pronoun] 学 [language]` = {who 1} learn{s} {lang 2}. (short; 学 with a language.)
  Fills: 我学汉语 (I learn Chinese) | 我学中文 (I learn Chinese) | 你学汉语 (You learn Chinese) | 你学中文 (You learn Chinese) | 他学汉语 (He learns Chinese) | 他学中文 (He learns Chinese) | 她学汉语 (She learns Chinese) | 她学中文 (She learns Chinese) | 我们学汉语 (We learn Chinese) | 我们学中文 (We learn Chinese) | 你们学汉语 (You learn Chinese) | 你们学中文 (You learn Chinese) | 他们学汉语 (They learn Chinese) | 他们学中文 (They learn Chinese) | 大家学汉语 (Everyone learns Chinese) | 大家学中文 (Everyone learns Chinese) | 您学汉语 (You learn Chinese) | 您学中文 (You learn Chinese) | 她们学汉语 (They learn Chinese) | 她们学中文 (They learn Chinese)
- T-write-characters: `[pronoun] 写 [language]` = {who 1} write{s} {2}s. (short; 写 with characters: 汉字 or 字.)
  Fills: 我写汉字 (I write Chinese characters) | 我写字 (I write characters) | 你写汉字 (You write Chinese characters) | 你写字 (You write characters) | 他写汉字 (He writes Chinese characters) | 他写字 (He writes characters) | 她写汉字 (She writes Chinese characters) | 她写字 (She writes characters) | 我们写汉字 (We write Chinese characters) | 我们写字 (We write characters) | 你们写汉字 (You write Chinese characters) | 你们写字 (You write characters) | 他们写汉字 (They write Chinese characters) | 他们写字 (They write characters) | 大家写汉字 (Everyone writes Chinese characters) | 大家写字 (Everyone writes characters) | 您写汉字 (You write Chinese characters) | 您写字 (You write characters) | 她们写汉字 (They write Chinese characters) | 她们写字 (They write characters)
- T-this-animal: `这 只 [animal] 很 [小/大/漂亮/好看]` = This {1} is very {2}. (short; 只 counts animals: 这只猫.)
  Fills: 这只猫很小 (This cat is very small) | 这只猫很大 (This cat is very big) | 这只猫很漂亮 (This cat is very pretty) | 这只猫很好看 (This cat is very nice to look at) | 这只狗很小 (This dog is very small) | 这只狗很大 (This dog is very big) | 这只狗很漂亮 (This dog is very pretty) | 这只狗很好看 (This dog is very nice to look at)
- T-and-friends: `[pronoun] [conjunction] [老师/同学/医生] 是 朋友` = {who 1} {2} {who 3} are friends. (short; 和 joins two people.)
  Fills: 我和老师是朋友 (I and the teacher are friends) | 我和同学是朋友 (I and the classmate are friends) | 我和医生是朋友 (I and the doctor are friends) | 你和老师是朋友 (You and the teacher are friends) | 你和同学是朋友 (You and the classmate are friends) | 你和医生是朋友 (You and the doctor are friends) | 他和老师是朋友 (He and the teacher are friends) | 他和同学是朋友 (He and the classmate are friends) | 他和医生是朋友 (He and the doctor are friends) | 她和老师是朋友 (She and the teacher are friends) | 她和同学是朋友 (She and the classmate are friends) | 她和医生是朋友 (She and the doctor are friends) | 您和老师是朋友 (You and the teacher are friends) | 您和同学是朋友 (You and the classmate are friends) | 您和医生是朋友 (You and the doctor are friends)
- T-cats-and-dogs: `[pronoun] 喜欢 猫 [conjunction] 狗` = {who 1} like{s} cats {2} dogs. (short; 和 joins two nouns.)
  Fills: 我喜欢猫和狗 (I like cats and dogs) | 你喜欢猫和狗 (You like cats and dogs) | 他喜欢猫和狗 (He likes cats and dogs) | 她喜欢猫和狗 (She likes cats and dogs) | 我们喜欢猫和狗 (We like cats and dogs) | 你们喜欢猫和狗 (You like cats and dogs) | 他们喜欢猫和狗 (They like cats and dogs) | 大家喜欢猫和狗 (Everyone likes cats and dogs) | 您喜欢猫和狗 (You like cats and dogs) | 她们喜欢猫和狗 (They like cats and dogs)
- T-tomorrow-do: `[pronoun] 明天 [action]` = {who 1} {2}{s} tomorrow. (short; The time word comes before the verb.)
  Fills: 我明天工作 (I work tomorrow) | 我明天学习 (I study tomorrow) | 我明天上班 (I go to work tomorrow) | 我明天上课 (I attend class tomorrow) | 我明天休息 (I rest tomorrow) | 你明天工作 (You work tomorrow) | 你明天学习 (You study tomorrow) | 你明天上班 (You go to work tomorrow) | 你明天上课 (You attend class tomorrow) | 你明天休息 (You rest tomorrow) | 他明天工作 (He works tomorrow) | 他明天学习 (He studies tomorrow) | 他明天上班 (He go to works tomorrow) | 他明天上课 (He attend classs tomorrow) | 他明天休息 (He rests tomorrow) | 她明天工作 (She works tomorrow) | 她明天学习 (She studies tomorrow) | 她明天上班 (She go to works tomorrow) | 她明天上课 (She attend classs tomorrow) | 她明天休息 (She rests tomorrow) | 我们明天工作 (We work tomorrow) | 我们明天学习 (We study tomorrow) | 我们明天上班 (We go to work tomorrow) | 我们明天上课 (We attend class tomorrow) | 我们明天休息 (We rest tomorrow) | 你们明天工作 (You work tomorrow) | 你们明天学习 (You study tomorrow) | 你们明天上班 (You go to work tomorrow) | 你们明天上课 (You attend class tomorrow) | 你们明天休息 (You rest tomorrow) | 他们明天工作 (They work tomorrow) | 他们明天学习 (They study tomorrow) | 他们明天上班 (They go to work tomorrow) | 他们明天上课 (They attend class tomorrow) | 他们明天休息 (They rest tomorrow) | 大家明天工作 (Everyone works tomorrow) | 大家明天学习 (Everyone studies tomorrow) | 大家明天上班 (Everyone go to works tomorrow) | 大家明天上课 (Everyone attend classs tomorrow) | 大家明天休息 (Everyone rests tomorrow) | 您明天工作 (You work tomorrow) | 您明天学习 (You study tomorrow) | 您明天上班 (You go to work tomorrow) | 您明天上课 (You attend class tomorrow) | 您明天休息 (You rest tomorrow) | 她们明天工作 (They work tomorrow) | 她们明天学习 (They study tomorrow) | 她们明天上班 (They go to work tomorrow) | 她们明天上课 (They attend class tomorrow) | 她们明天休息 (They rest tomorrow)

### New difficulty-4 check items

- P3-c7 (items_sound.json, lesson 4, typed): Type the pinyin of 谢谢你 (thank you), with tone marks or numbers.
  Accepted: xièxie nǐ | xie4xie ni3 | xie4xie5 ni3 | xie4xie0 ni3
  Why: 谢谢 is xièxie: a falling tone, then a light neutral syllable; 你 keeps its third tone.
- P2-c7 (items_sound.json, lesson 9, typed): Type the pinyin of 是 and then 四, with tone marks or numbers.
  Accepted: shì sì | shi4 si4
  Why: 是 starts with sh and 四 with s; both have the falling fourth tone.
- V1-c6 (items_sound.json, lesson 6, typed): Read: 她是我妈妈，他是我爸爸。 Who is the man? Type one English word.
  Accepted: father | dad | my father | my dad | the father
  Why: 他 with the person part is he, and the sentence with 他 names 爸爸.
- V2-c21 (items_sound.json, lesson 23, typed): Read: 我明天去书店买书。 Where is the writer going tomorrow? Type it in English.
  Accepted: bookshop | the bookshop | bookstore | the bookstore | to the bookshop | to the bookstore | book shop | book store | a bookshop | a bookstore
  Why: 书店 is built from 书 (book) and 店 (shop): a bookshop.
- G2-c13 (items_sentence.json, lesson 16, rubric): Ask a friend in Mandarin on which day of the week she goes to the hospital.
  Accepted: 你星期几去医院 | 你星期几去医院呢 | 星期几去医院 | 你哪天去医院
  Meaning: Which day of the week do you go to the hospital?
  Why: 星期几 asks for the day; it stands where the answer would go, before the verb, with no 吗.
- G3-c11 (items_sentence.json, lesson 16, rubric): Say in Mandarin: 'Yesterday I did not buy a book; I bought a cup.'
  Accepted: 我昨天没买书，我买了一个杯子 | 昨天我没买书，我买了一个杯子 | 我昨天没有买书，我买了一个杯子 | 昨天我没有买书，我买了一个杯子 | 我昨天没买书，买了一个杯子 | 我昨天没买书，我买了杯子 | 昨天我没买书，买了一个杯子 | 我昨天没有买书，买了一个杯子
  Meaning: Yesterday I did not buy a book; I bought a cup.
  Why: 没 says the book was not bought, with no 了; the cup that was bought takes 了 after 买.
- Q4-c7 (items_sentence.json, lesson 16, rubric): In a shop you want three cups of tea. Ask what they cost.
  Accepted: 三杯茶多少钱 | 我要三杯茶，多少钱 | 我想要三杯茶，多少钱 | 请给我三杯茶，多少钱
  Meaning: How much are three cups of tea?
  Why: The amount with its measure word comes first, then 多少钱.
- Q3-c10 (items_sentence.json, lesson 15, rubric): Say in Mandarin: 'On Saturday at nine in the morning I go to the shop.'
  Accepted: 星期六上午九点我去商店 | 我星期六上午九点去商店 | 星期六早上九点我去商店 | 我星期六早上九点去商店
  Meaning: On Saturday at nine in the morning I go to the shop.
  Why: The big time comes first: the day, the part of the day, then the hour, all before 去.
- L1-c25 (items_location.json, lesson 6, rubric): Say in Mandarin: 'That is not my book; it is his.'
  Accepted: 那不是我的书，是他的 | 那不是我的书，那是他的 | 那不是我的书，是他的书 | 那不是我的书，那是他的书
  Meaning: That is not my book; it is his.
  Why: 的 after a person says whose it is, and 他的 can stand alone when the thing is clear.
- L2-c21 (items_reading.json, lesson 21, rubric): Say in Mandarin: 'My mobile phone is not on the table; it is under the chair.'
  Accepted: 我的手机不在桌子上，在椅子下面 | 我的手机不在桌子上，在椅子下 | 我的手机不在桌子上，它在椅子下面 | 我的手机不在桌子上面，在椅子下面 | 手机不在桌子上，在椅子下面 | 我的手机不在桌子上，在椅子下边
  Meaning: My mobile phone is not on the table; it is under the chair.
  Why: 不在 says where it is not; the place word follows the thing: 桌子上, 椅子下面.
- C2-c6 (items_reading.json, lesson 15, typed): Read: 今天下午我不去商店了，我在家。 Where is the writer this afternoon? Type one English word.
  Accepted: home | at home | the home
  Why: 不去商店了 drops the plan for the shop; 我在家 says where the writer is.
- C3-c7 (items_reading.json, lesson 17, typed): Read: 我星期四上午在医院，下午在学校。星期五我在家。 Where is the writer on Thursday afternoon? Type one English word.
  Accepted: school | at school | the school | in school
  Why: Thursday (星期四) has two parts: the morning at the hospital, the afternoon (下午) at school.
- A2-c10 (items_reading.json, lesson 17, rubric): Say in Mandarin: 'It is very hot today. I want to drink water.'
  Accepted: 今天很热，我想喝水 | 今天天气很热，我想喝水 | 今天很热，我要喝水 | 今天天气很热，我要喝水 | 今天太热了，我想喝水
  Meaning: It is very hot today. I want to drink water.
  Why: 很 joins the weather to 热 with no 是; 想 comes before 喝.
- A1-c25 (items_reading.json, lesson 19, rubric): A new classmate asks 你家有几个人？ Say there are four: your father, your mother, your older brother and you.
  Accepted: 我家有四个人，爸爸、妈妈、哥哥和我 | 我家有四个人，爸爸，妈妈，哥哥和我 | 我家有四口人，爸爸、妈妈、哥哥和我 | 我家有四个人：爸爸、妈妈、哥哥和我 | 我家有四个人，爸爸妈妈哥哥和我
  Meaning: There are four people in my family: my father, my mother, my older brother and me.
  Why: 我家有 with the number and 个人 gives the count; 和 joins the last person.

### Item fixes

- C2-c1: Read: 星期三下午四点，我在学校。 When will the writer be at school? Wednesday at four in the morning / Wednesday at four in the afternoon / Thursday at four in the afternoon / Thursday at four in the morning Answer: Wednesday at four in the afternoon
- C2-r1: Read in chunks: 星期三 / 下午 / 四点 / 我在学校. Which chunk tells the hour? 星期三 / 下午 / 四点 Answer: 四点
- L2-w2: Scene: a cat inside the hospital. Where is the cat? Answer in Mandarin. Answer: 猫在医院里

### Picture fillers (course/vocabulary.json imageFillers)

An action with no picture of its own now shows the picture of the word in its slot.

- 有: 猫 狗 钱 手机 电脑 电视 杯子 书 衣服 车
- 去: 学校 商店 医院 超市 饭店 书店 电影院 公司 大学
- 回: 家 学校 公司
- 来: 学校 医院 商店
- 到: 学校 家 公司 医院
- 喜欢: 猫 狗 茶 苹果 水果 包子 饺子 面条儿 米饭 面包 牛奶
- 爱: 猫 狗
- 卖: 苹果 水果 包子 面包 鸡蛋 饺子 衣服 书 手机 电脑
- 看见: 猫 狗 车 飞机 火车
- 认识: 老师 医生 学生
- 开: 电视 电脑

Points to judge first: 我喜欢这个电视 (电视 as a set, not a programme), 老师对我说不客气 without a thank-you before it, 我和老师说你好
(跟 may be more usual), 飞机来了, 我买了一点儿茶, and A1-c25 asked with 几个人 where 几口人 is the set phrase.

## 3. TODO-6953: register notes, confusable groups and the Tutor contrast

### Register notes (course/usage.json `register`)

Each note is shown with the word; the Chinese in it is every course word, and names are written in pinyin.

- 岁: To ask a child's age, say 你几岁？ 几 expects a small number. Asking an adult you have just met how old they are is personal, as in many places, so it is usually left out.
- 家: 家 is both home and family: 回家 is to go home, and 我家有四个人 counts the people of a family. 你家在哪儿？ is a friendly question when you get to know someone.
- 口: 口 counts people only in the set question about a family and its answer: 你家有几口人？ 我家有三口人。 个 works too: 我家有三个人。
- 块: 块 is the yuan as people say it in a shop: 十块. Prices are spoken with 块 and written with 元.
- 元: 元 is the yuan as it is written on price tags, menus and receipts: 十元. In a shop people say 块.
- 多少: 这个多少钱？ is the everyday way to ask a price in any shop. It is not rude; 请问 before it sounds softer.
- 吃: 吃了吗？ (have you eaten?) is an old friendly greeting between people who know each other, not an invitation. A short 吃了 is enough as an answer.
- 喝: A host often offers tea or water: 喝茶吗？ or 请喝茶。 Taking it with a 谢谢 is polite.
- 茶: Tea is often offered to a guest at home, and many restaurants bring it to the table: 请喝茶。
- 一下: 一下 after a verb makes a request softer, like a quick try: 请看一下, 我问一下. It sounds friendlier than the verb alone.
- 一点儿: 一点儿 softens a request: 请说慢一点儿. 我会说一点儿汉语 (I can speak a little Chinese) is also the usual modest answer when someone says your Chinese is good.
- 老师: A teacher is called by family name and 老师, as in Wáng lǎoshī (Teacher Wang). Students greet a teacher with 老师好, and 老师 alone is a polite way to call one.
- 医生: A doctor is called by family name and 医生, like a teacher: Wáng yīshēng.
- 先生: 先生 after a family name is Mr: Wáng xiānsheng is Mr Wang. It is polite and a little formal, for a man you do not know well.
- 女士: 女士 after a family name is Ms: Lǐ nǚshì is Ms Li. It is polite and formal, and it is common in announcements and on letters.
- 小朋友: Adults call any child 小朋友 in a friendly way, also a child they do not know: 小朋友，你好！
- 哥哥: 哥哥 is also a friendly way to call a young man a little older than you who is not family.
- 姐姐: 姐姐 is also a friendly way to call a young woman a little older than you who is not family.
- 大家: 大家好 greets a whole group at once: a teacher to a class, or someone who starts to speak to a room.
- 名字: 你叫什么名字？ asks a name. To an older person or a teacher, 您 is more polite: 您叫什么名字？
- 吧: 吧 turns a sentence into a soft suggestion: 我们去吧. It sounds friendlier than an order.
- 不要: 不要 tells someone not to do something: 不要说话. It is direct; 请 before it makes it softer: 请不要说话。
- 没事: 没事 is an easy, friendly answer among friends to 对不起, and often to 谢谢 too: it is nothing.

### Confusable groups (course/confusables.json)

A missed word that has one of these characters now shows its group and line in the Tutor feedback, after
"Easy to mix up by shape:" or "Easy to mix up by sound:".

- look 午 牛: 午 (noon, in 中午 and 下午) has no stroke sticking out at the top. In 牛 (in 牛奶) the middle stroke goes up through the top line.
- look 日 白 百: 日 (sun, day) is a closed box with one line inside. 白 (white, in 白天) is 日 with a short stroke on top. 百 (hundred) is 白 with one more line across the top.
- look 大 天: 天 (sky, day) is 大 (big) with one more line across the top.
- look 米 来: 来 (to come) is 米 (rice, in 米饭) with one more line across the top.
- look 了 子: 子 (child, in 儿子) is 了 with one more line across the middle.
- look 子 字: 字 (character) is 子 (child) under a roof.
- look 几 儿: In 几 (how many) a line closes the top. 儿 (in 哪儿) is two strokes that stand apart, with nothing on top.
- look 们 问 间: All three have the same door shape. 们 (in 我们) has the person part on the left of it, 问 (to ask) has 口 inside it, and 间 (in 房间) has 日 inside it.
- look 我 找: 找 (to look for) has the hand part on the left. 我 (I) has one more slanting stroke at the top left.
- look 那 哪: 哪 (which, in 哪儿) is 那 (that) with 口 on the left. Question words often have this mouth part: 哪, 吗, 呢.
- look 妈 吗: Both have the same right part and sound ma. 妈 (mum) has the woman part 女 on the left; 吗 (the question word) has 口 on the left.
- sound 前 钱: Both are qián. 前 is in front (前面); 钱 is money (多少钱).
- sound 做 坐: Both are zuò. 做 is to do or make (做饭); 坐 is to sit or to travel by (坐车).
- sound 见 件: Both are jiàn. 见 is to see or meet (再见); 件 counts clothes and matters (一件衣服).
- sound 课 客: Both are kè. 课 is a class (上课); 客 is in 不客气 (you are welcome).
- sound 知 只: Both are zhī. 知 is in 知道 (to know); 只 counts animals (一只猫).
- sound 七 期: Both are qī. 七 is seven; 期 is in 星期 (week).
- sound 一 衣 医: All three are yī. 一 is one; 衣 is in 衣服 (clothes); 医 is in 医生 and 医院.
- sound 十 时: Both are shí. 十 is ten; 时 is in 时候 and 时间 (time).
- sound 有 友: Both are yǒu. 有 is to have; 友 is in 朋友 (friend), where it is said lightly.

Points to judge first: the 吃了吗 greeting note (it may read as dated), 口 limited to the family question,
哥哥 and 姐姐 for people who are not family, 有 友 as a sound pair (友 is light in 朋友), and the stroke wording of
午 牛 and 我 找.
