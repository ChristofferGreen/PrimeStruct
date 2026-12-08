# StepByStep graded stories, December 2026 (for native-speaker review)

The stories of the word groups were expanded into graded dialogues and short narratives of 15 to 25 lines with 4 or 5
comprehension questions each: groups 1 to 15 by TODO-6948, groups 16 to 29 by TODO-6949. They were written without a
native reader and wait for the review of TODO-6563 (groups 1 to 5) and TODO-6716 (groups 6 to 29). This file holds the
full text of every new story in one place; the data is in `examples/apps/hsk1_tutor/course/groups.json` (`story` and
`questions` of each group).

Every line uses only the words the learner has met by its group (the course check and the app's startup validation
enforce this). Names (李明 Lǐ Míng, 王红 Wáng Hóng, 张伟 Zhāng Wěi, 大卫 Dàwèi) need no vocabulary entry. The learner sees
only the Chinese with the speaker's name before a dialogue line; the English column is the line's stored meaning, never
shown on the story page. A question's answer may list accepted variants, separated by "or".

Points a reader should judge first: the guessing game of group 1 and the phone numbers of group 5 (both forced by a tiny
vocabulary), 我好高兴 (group 2), 他是你什么人 and 这些人我都不认识 (group 7), 我们是去年十月十一号认识的 (group 12), 我和王老师学习 and
你和谁住 (group 15), and short replies that start with 是 (yes) or 不是 (no). In groups 16 to 29: 我能做吗 and 你做吧
(group 19), 八百五十块吧 (group 20), 爸爸的车不能开了 for a car that will not start and 二十分钟到 (group 24), 你会是一个好老师
(group 25), 这是“人”字 as the answer to 这个字怎么读 (group 26), 这件小的呢 and 我要这件新的 with the noun left out after the
measure word (group 28), and 你的病不是大病 and 好一点儿了 (group 29).

## 1. Me and you (`me-and-you`)

Scene: A guessing game: Li Ming has his eyes covered and guesses who is speaking.

17 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 王红 | 你好！ | Hello! |
| 2 | 李明 | 是你吗，王红？ | Is that you, Wang Hong? |
| 3 | 王红 | 是我！ | Yes, it's me! |
| 4 | 张伟 | 你好！ | Hello! |
| 5 | 李明 | 是你吗，张伟？ | Is that you, Zhang Wei? |
| 6 | 张伟 | 不是我！ | It's not me! |
| 7 | 王红 | 是他，是他！ | It is him, it is him! |
| 8 | 张伟 | 好，是我。 | OK, it's me. |
| 9 | 李明 | 你们好！ | Hello, you two! |
| 10 | 李明 | 是你们吗？ | Is that you two? |
| 11 | 王红 | 不是我们。 | It's not us. |
| 12 | 张伟 | 不是我，不是她。 | Not me, and not her. |
| 13 | 李明 | 是人吗？ | Is it a person? |
| 14 | 王红 | 不是人。 | It's not a person. |
| 15 | 李明 | 不是人？是它！ | Not a person? Then it's it (an animal)! |
| 16 | 张伟 | 是，是它！ | Yes, it's it! |
| 17 | 李明 | 你好！ | Hello, you! (to the animal) |

Questions:

- me-and-you-q1 (choice): In the story, who first says it is not him, and then says it is? Options: Zhang Wei / Li Ming / Wang Hong. Answer: Zhang Wei. Why: Zhang Wei answers 不是我 (it's not me), Wang Hong says 是他 (it is him), and then he says 好，是我: OK, it's me.
- me-and-you-q2 (choice): At the end, it is not a person. Which word does Li Ming use for it? Options: 它 / 他 / 她 / 你们. Answer: 它. Why: 它 is it, for an animal or a thing. 他 is he and 她 is she, both for people, and 你们 is you all.
- me-and-you-q3 (choice): Li Ming asks if it is the two friends. What do they answer? Options: 不是我们 / 是我们 / 不是你们 / 是你们. Answer: 不是我们. Why: The friends speak of themselves, so they say 我们 (we), and 不 before 是 says it is not: 不是我们, it's not us.
- me-and-you-q4 (typed): Write in characters: Is it them (two women)? Answer: 是她们吗 or 是她们吗？. Why: 她们 is they for women only (他们 for men or a mixed group), and 吗 at the end turns 是她们 into a yes-no question.

## 2. Greetings and manners (`greetings`)

Scene: Wang Hong comes to a party at Li Ming's with Zhang Wei, then gets a phone call and has to leave.

16 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 王红 | 你好，李明！ | Hello, Li Ming! |
| 2 | 李明 | 王红，你好！请！ | Wang Hong, hello! Come in, please! |
| 3 | 王红 | 谢谢！ | Thank you! |
| 4 | 王红 | 张伟，你认识李明？ | Zhang Wei, do you know Li Ming? |
| 5 | 张伟 | 我认识他！李明，你好！ | I know him! Hello, Li Ming! |
| 6 | 李明 | 你认识我？我好高兴！ | You know me? I'm so glad! |
| 7 | 李明 | 请！请！ | Please, help yourselves! |
| 8 | 张伟 | 谢谢！ | Thank you! |
| 9 | 李明 | 不客气！ | You're welcome! |
| 10 | 张伟 | 对不起！ | Sorry! (Zhang Wei bumps into Li Ming) |
| 11 | 李明 | 没关系，没事！ | It doesn't matter, it's nothing! |
| 12 | 王红 | 喂，你好！ | Hello? (Wang Hong answers her phone) |
| 13 | 王红 | 好，好，再见！ | OK, OK, goodbye! |
| 14 | 王红 | 李明，谢谢你！再见！ | Li Ming, thank you! Goodbye! |
| 15 | 李明 | 不客气！再见！ | You're welcome! Goodbye! |
| 16 | 张伟 | 再见！ | Goodbye! |

Questions:

- greetings-q1 (choice): In the story, Zhang Wei says sorry. What does Li Ming answer? Options: 没关系 / 不客气 / 再见 / 谢谢. Answer: 没关系. Why: Someone who says 对不起 is answered with 没关系, it does not matter. 不客气 answers thanks, and 再见 is goodbye.
- greetings-q2 (choice): How does Li Ming feel when Zhang Wei knows him? Options: He is very glad. / He is sorry. / He wants to leave.. Answer: He is very glad.. Why: Li Ming says 我好高兴: 好 before 高兴 means so, and 高兴 is glad. Being sorry would be 对不起.
- greetings-q3 (choice): What does Wang Hong say when she answers the phone? Options: 喂 / 请 / 谢谢 / 再见. Answer: 喂. Why: 喂 is hello on the phone. 请 is please, 谢谢 thank you and 再见 goodbye.
- greetings-q4 (typed): Write in characters: Thank you all (more than one person). Answer: 谢谢你们 or 谢谢你们！. Why: 谢谢 is thank you and 你们 is you for more than one person, so thanking a group is 谢谢你们.

## 3. People and who they are (`people`)

Scene: Li Ming and Wang Hong meet at school and work out who everyone is.

17 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 你是学生？ | Are you a student? |
| 2 | 王红 | 是，我是学生。 | Yes, I am a student. |
| 3 | 李明 | 我是李明。我们是同学！ | I am Li Ming. We are classmates! |
| 4 | 王红 | 我是王红。 | I am Wang Hong. |
| 5 | 李明 | 他是老师？ | Is he a teacher? |
| 6 | 王红 | 他不是老师。 | He is not a teacher. |
| 7 | 王红 | 他是王先生，他是医生。 | He is Mr. Wang, and he is a doctor. |
| 8 | 李明 | 她是老师？ | Is she a teacher? |
| 9 | 王红 | 是，她是李老师。 | Yes, she is Teacher Li. |
| 10 | 李明 | 他们是学生？ | Are they students? |
| 11 | 王红 | 不是，他们是小朋友。 | No, they are little children. |
| 12 | 李明 | 她是医生？ | Is she a doctor? |
| 13 | 王红 | 是，她是张女士，她是医生。 | Yes, she is Ms. Zhang, and she is a doctor. |
| 14 | 老师 | 你们是学生？ | Are you students? |
| 15 | 王红 | 是，我们是学生。您是李老师？ | Yes, we are students. Are you Teacher Li? |
| 16 | 老师 | 是，我是李老师。 | Yes, I am Teacher Li. |
| 17 | 老师 | 大家是朋友！ | We are all friends here! |

Questions:

- people-q1 (choice): In the story, who is Teacher Li? Options: A woman / A man / A child. Answer: A woman. Why: Li Ming asks 她是老师？ and Wang Hong says yes, she is Teacher Li. 她 is she; he would be 他.
- people-q2 (choice): In the story, Li Ming asks if some people are students. What are they? Options: 小朋友 / 老师 / 医生 / 先生. Answer: 小朋友. Why: Wang Hong says 不是 and then 他们是小朋友: they are little children, not students.
- people-q3 (choice): What does Wang Hong say about Mr. Wang? Options: 他是医生 / 他不是医生 / 她是医生 / 她不是医生. Answer: 他是医生. Why: Mr. Wang is a man, so he is 他, and the story says he is not a teacher but a doctor: 他是医生.
- people-q4 (typed): Write in characters: She is not a student. Answer: 她不是学生 or 她不是学生。. Why: 不 goes right before 是: 她不是学生. 她 is she; 他 would be he.

## 4. Very, also, all and question particles (`very-also-all`)

Scene: Li Ming meets his teacher, Teacher Wang, and introduces his friends.

17 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 王老师，您好！ | Hello, Teacher Wang! |
| 2 | 老师 | 李明，你好！你好吗？ | Hello, Li Ming! How are you? |
| 3 | 李明 | 我很好，谢谢！您呢？ | I'm very well, thank you! And you? |
| 4 | 老师 | 我也很好。他是你同学吗？ | I'm very well too. Is he your classmate? |
| 5 | 李明 | 是，他是我同学，也是我朋友。 | Yes, he is my classmate and my friend too. |
| 6 | 李明 | 他是张伟。 | He is Zhang Wei. |
| 7 | 张伟 | 老师好！ | Hello, teacher! |
| 8 | 老师 | 你好，张伟！很高兴认识你。 | Hello, Zhang Wei! Nice to meet you. |
| 9 | 张伟 | 我也很高兴认识您！ | I'm very glad to meet you too! |
| 10 | 老师 | 王红和你们是同学吗？ | Are Wang Hong and you classmates? |
| 11 | 李明 | 是，我们都是同学。 | Yes, we are all classmates. |
| 12 | 王红 | 老师好！你们好！ | Hello, teacher! Hi, you two! |
| 13 | 老师 | 王红，你好！你们都是好朋友吧？ | Hello, Wang Hong! You are all good friends, I suppose? |
| 14 | 王红 | 是，我们都是好朋友！ | Yes, we are all good friends! |
| 15 | 老师 | 真好！ | How nice! |
| 16 | 老师 | 好，再见！ | Well, goodbye! |
| 17 | 李明 | 老师再见！ | Goodbye, teacher! |

Questions:

- very-also-all-q1 (choice): In the story, how is Teacher Wang? Options: 很好 / 不好 / 很高兴 / 不高兴. Answer: 很好. Why: The teacher answers 我也很好: I am very well too. 也 means too, and 很 is very.
- very-also-all-q2 (choice): In the story, what are Li Ming, Zhang Wei and Wang Hong? Options: 同学 / 老师 / 医生 / 小朋友. Answer: 同学. Why: Li Ming says 我们都是同学: we are all classmates. 都 means all of them.
- very-also-all-q3 (choice): In the story, what is Zhang Wei to Li Ming? Options: A classmate and a friend / Only a classmate / Only a friend / His teacher. Answer: A classmate and a friend. Why: Li Ming says he is 我同学，也是我朋友: my classmate, and also (也) my friend.
- very-also-all-q4 (typed): Write in characters: We are all students. Answer: 我们都是学生 or 我们都是学生。. Why: 都 (all) comes after the subject and before 是: 我们都是学生.
- very-also-all-q5 (typed): Write in characters: Are you a teacher too? Answer: 你也是老师吗 or 您也是老师吗 or 你也是老师吗？ or 您也是老师吗？. Why: 也 (too) comes before 是, and 吗 at the end makes the question: 你也是老师吗？

## 5. Numbers to ten and beyond (`numbers`)

Scene: Wang Hong and Li Ming give each other their phone numbers and check them.

15 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 王红 | 一三八，六零二五，九四七一。 | 138, 6025, 9471. (Wang Hong reads out her phone number) |
| 2 | 李明 | 一三八？ | 138? |
| 3 | 王红 | 是，一三八。 | Yes, 138. |
| 4 | 李明 | 是六零五二吗？ | Is it 6052? |
| 5 | 王红 | 不是六零五二，是六零二五。 | Not 6052, it's 6025. |
| 6 | 李明 | 好，六零二五。 | OK, 6025. |
| 7 | 李明 | 是九四七一吗？ | Is it 9471? |
| 8 | 王红 | 是，九四七一。 | Yes, 9471. |
| 9 | 李明 | 好！一三八，六零二五，九四七一。 | Good! 138, 6025, 9471. |
| 10 | 李明 | 一五九，三三零七，八八六二。 | 159, 3307, 8862. (Li Ming reads out his number) |
| 11 | 王红 | 一五九，三三零七…… | 159, 3307... |
| 12 | 王红 | 是八六八二吗？ | Is it 8682? |
| 13 | 李明 | 不是八六八二，是八八六二。 | Not 8682, it's 8862. |
| 14 | 王红 | 八八六二，好！ | 8862, OK! |
| 15 | 王红 | 一五九，三三零七，八八六二。好！ | 159, 3307, 8862. Got it! |

Questions:

- numbers-q1 (choice): What are the middle four digits of Wang Hong's number? Options: 六零二五 / 六零五二 / 二五六零 / 五二六零. Answer: 六零二五. Why: Li Ming asks 是六零五二吗？ and Wang Hong answers 不是六零五二，是六零二五: not 6052 but 6025.
- numbers-q2 (choice): What are the last four digits of Li Ming's number? Options: 八八六二 / 八六八二 / 六二八八 / 八六二二. Answer: 八八六二. Why: Wang Hong asks about 八六八二, and Li Ming says 不是八六八二，是八八六二.
- numbers-q3 (choice): Which three digits does Wang Hong's number start with? Options: 一三八 / 一五九 / 一三九 / 一五八. Answer: 一三八. Why: Her number starts 一三八 (138); Li Ming's starts 一五九 (159).
- numbers-q4 (typed): Write 105 in characters. Answer: 一百零五. Why: One hundred is 一百, and 零 marks the empty tens place before 五: 一百零五. 一百五 would be 150.
- numbers-q5 (typed): Write in characters: Is it forty? Answer: 是四十吗 or 是四十吗？. Why: Forty is four tens, 四十 (十四 is fourteen), and 是……吗 asks whether it is.

## 6. This and that (`this-and-that`)

Scene: Li Ming shows Wang Hong photos from his school.

15 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 这是我。 | This is me. |
| 2 | 王红 | 这些人是你的同学？ | Are these people your classmates? |
| 3 | 李明 | 是，这些人是我的同学。 | Yes, these people are my classmates. |
| 4 | 王红 | 有的是男同学，有的是女同学。 | Some are boys and some are girls. |
| 5 | 王红 | 他们是你的朋友？ | Are they your friends? |
| 6 | 李明 | 有些是我的朋友，有些不是。 | Some are my friends and some are not. |
| 7 | 李明 | 这个女同学是我的朋友。 | This girl is my friend. |
| 8 | 王红 | 那个人是你的老师？ | Is that person your teacher? |
| 9 | 李明 | 是，那是我的老师。 | Yes, that is my teacher. |
| 10 | 王红 | 那些人是老师？ | Are those people teachers? |
| 11 | 李明 | 不是，那些人是医生。 | No, those people are doctors. |
| 12 | 王红 | 这个小朋友是你？ | Is this little child you? |
| 13 | 李明 | 不是，那个小朋友是我。 | No, that little child is me. |
| 14 | 王红 | 这个小朋友是你的同学？ | Is this little child your classmate? |
| 15 | 李明 | 是，他是我的同学。 | Yes, he is my classmate. |

Questions:

- this-and-that-q1 (choice): In the story, what are those people farther away? Options: 医生 / 老师 / 学生 / 同学. Answer: 医生. Why: 那些 is those (farther away), and Li Ming says 那些人是医生: those people are doctors, not teachers.
- this-and-that-q2 (choice): Wang Hong asks if the people in the photo are Li Ming's friends. What does he answer? Options: Some are and some are not. / They all are. / None of them are.. Answer: Some are and some are not.. Why: 有些……，有些不是 means some are, some are not.
- this-and-that-q3 (choice): In the story, which little child is Li Ming? Options: 那个小朋友 / 这个小朋友 / 那些小朋友 / 这些小朋友. Answer: 那个小朋友. Why: Li Ming says this child is not him: 那个小朋友是我, that one is. 这 is this, 那 is that, and 这些 and 那些 are plural.
- this-and-that-q4 (typed): Write in characters: This is my teacher. Answer: 这是我的老师 or 这是我老师 or 这是我的老师。 or 这是我老师。. Why: 这 is this, and 的 links 我 to what is mine: 我的老师. With family and close people 的 is often left out.

## 7. Asking questions (`questions`)

Scene: Wang Hong visits Li Ming's school, where she knows nobody.

20 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 王红 | 李明，那个人是谁？ | Li Ming, who is that person? |
| 2 | 李明 | 哪个人？ | Which person? |
| 3 | 王红 | 那个男人。他是你什么人？ | That man. What is he to you? |
| 4 | 李明 | 他是我的老师，王老师。 | He is my teacher, Teacher Wang. |
| 5 | 王红 | 他怎么样？ | What is he like? |
| 6 | 李明 | 王老师很好。 | Teacher Wang is very nice. |
| 7 | 王红 | 那个女士呢？她是谁？ | And that lady? Who is she? |
| 8 | 李明 | 她是张医生。 | She is Doctor Zhang. |
| 9 | 王红 | 哪些人是你的同学？ | Which people are your classmates? |
| 10 | 李明 | 这些人都是我的同学。 | These people are all my classmates. |
| 11 | 王红 | 那些小朋友呢？ | And those children? |
| 12 | 李明 | 那些小朋友，我不认识。 | Those children, I don't know them. |
| 13 | 李明 | 王红，你怎么不高兴？ | Wang Hong, why are you not happy? |
| 14 | 王红 | 这些人我都不认识。 | I don't know any of these people. |
| 15 | 李明 | 没关系！我们都是朋友。 | Never mind! We are all friends. |
| 16 | 李明 | 同学们，这是王红！ | Everyone, this is Wang Hong! |
| 17 | 老师 | 王红，你好！ | Hello, Wang Hong! |
| 18 | 王红 | 老师好！ | Hello, teacher! |
| 19 | 老师 | 你怎么样？ | How are you doing? |
| 20 | 王红 | 我很好，谢谢老师！ | I'm very well, thank you, teacher! |

Questions:

- questions-q1 (choice): In the story, who is the man Wang Hong asks about? Options: 老师 / 医生 / 同学 / 朋友. Answer: 老师. Why: Li Ming answers 他是我的老师: he is my teacher, Teacher Wang. The lady is the doctor.
- questions-q2 (choice): In the story, what is the lady? Options: 医生 / 老师 / 学生 / 小朋友. Answer: 医生. Why: Li Ming says 她是张医生: she is Doctor Zhang.
- questions-q3 (choice): Why is Wang Hong not happy? Options: She does not know these people. / She does not like the teacher. / She is not a student.. Answer: She does not know these people.. Why: She says 这些人我都不认识: these people, I know none of them. 怎么 before a verb or adjective asks why.
- questions-q4 (typed): Write in characters: Who is she? Answer: 她是谁 or 她是谁？. Why: 谁 (who) stands where the answer would stand: 她是张医生, so 她是谁？ No 吗 is needed with a question word.
- questions-q5 (choice): Which question means "Which ones are teachers?" Options: 哪些是老师？ / 哪个是老师？ / 那些是老师？ / 那个是老师？. Answer: 哪些是老师？. Why: 哪 asks which, 那 points at that; 些 makes it plural, so 哪些 is which ones.

## 8. Names and countries (`names-countries`)

Scene: David, a student from abroad, meets Wang Hong and Li Ming.

17 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 大卫是学生，他不是中国人。 | David is a student; he is not Chinese. |
| 2 |  | 他和王红说话。 | He talks with Wang Hong. |
| 3 | 大卫 | 你好！请问，你叫什么名字？ | Hello! Excuse me, what is your name? |
| 4 | 王红 | 我叫王红。你呢？ | My name is Wang Hong. And you? |
| 5 | 大卫 | 我叫大卫。 | My name is David. |
| 6 | 王红 | 大卫，你是中国人吗？ | David, are you Chinese? |
| 7 | 大卫 | 不是，我不是中国人。你呢？ | No, I am not Chinese. And you? |
| 8 | 王红 | 我是中国人。 | I am Chinese. |
| 9 | 王红 | 你的汉语很好！ | Your Chinese is very good! |
| 10 | 大卫 | 谢谢！我的汉语不太好。 | Thank you! My Chinese is not very good. |
| 11 | 王红 | 不，你的中文非常好！ | No, your Chinese is excellent! |
| 12 | 王红 | 他叫李明，是我的同学。 | His name is Li Ming; he is my classmate. |
| 13 | 李明 | 你好，大卫！很高兴认识你。 | Hello, David! Nice to meet you. |
| 14 | 大卫 | 我也很高兴认识你！ | Nice to meet you too! |
| 15 | 老师 | 同学们，我们说中文，好吗？ | Everyone, let's speak Chinese, OK? |
| 16 | 大家 | 好！ | OK! |
| 17 | 大卫 | 好！我们都说汉语！ | Great! We all speak Chinese! |

Questions:

- names-countries-q1 (choice): In the story, who is not Chinese? Options: David / Wang Hong / Li Ming. Answer: David. Why: The story says 大卫……不是中国人, and David says it himself. Wang Hong says 我是中国人.
- names-countries-q2 (choice): What does David say about his own Chinese? Options: It is not very good. / It is very good. / It is excellent.. Answer: It is not very good.. Why: David says 我的汉语不太好: 不太 softens it to not very. 很好 is what Wang Hong says, and 非常好 is excellent.
- names-countries-q3 (choice): In the story, what is Li Ming to Wang Hong? Options: 同学 / 老师 / 朋友 / 医生. Answer: 同学. Why: Wang Hong says 他叫李明，是我的同学: he is my classmate.
- names-countries-q4 (typed): Write in characters: He speaks Chinese. Answer: 他说汉语 or 他说中文 or 他说汉语。 or 他说中文。. Why: 说 is to speak, and the language comes after it: 说汉语 or 说中文.
- names-countries-q5 (typed): In the story, what does the teacher ask the class to speak? Write the word in characters. Answer: 中文 or 汉语. Why: The teacher says 我们说中文，好吗？ 中文 and 汉语 both mean the Chinese language.

## 9. Counting things (`counting-things`)

Scene: Li Ming shows Zhang Wei a class photo.

15 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 这些人是我的同学。 | These people are my classmates. |
| 2 | 李明 | 我们是十个人。 | There are ten of us. |
| 3 | 李明 | 一半是男同学，一半是女同学。 | Half are boys and half are girls. |
| 4 | 张伟 | 第一个人是你？ | Is the first person you? |
| 5 | 李明 | 不是，第一个人是我的老师。 | No, the first person is my teacher. |
| 6 | 李明 | 第二个人是我。 | The second person is me. |
| 7 | 张伟 | 第三个人是王红？ | Is the third person Wang Hong? |
| 8 | 李明 | 是，第三个人是王红。 | Yes, the third person is Wang Hong. |
| 9 | 张伟 | 这个女同学是你的朋友？ | Is this girl your friend? |
| 10 | 李明 | 是，她是我的朋友。 | Yes, she is my friend. |
| 11 | 张伟 | 那两个人是老师？ | Are those two people teachers? |
| 12 | 李明 | 不是，他们是医生。 | No, they are doctors. |
| 13 | 张伟 | 这些人是你的朋友？ | Are these people your friends? |
| 14 | 李明 | 一半是我的朋友。 | Half of them are my friends. |
| 15 | 张伟 | 我是第十一个！ | I am the eleventh! |

Questions:

- counting-things-q1 (choice): In the story, how many people are in the photo? Options: 十个人 / 两个人 / 十二个人 / 二十个人. Answer: 十个人. Why: Li Ming says 我们是十个人: there are ten of us. Between a number and 人 comes the measure word 个.
- counting-things-q2 (choice): In the story, which person is Li Ming? Options: 第二个 / 第一个 / 第三个 / 第十个. Answer: 第二个. Why: 第 before a number makes an order: 第一个 is the first. The first is the teacher, 第二个人是我, and the third is Wang Hong.
- counting-things-q3 (choice): In the story, what are those two people? Options: 医生 / 老师 / 学生 / 小朋友. Answer: 医生. Why: Zhang Wei asks if they are teachers, and Li Ming says 不是，他们是医生.
- counting-things-q4 (typed): Write in characters: two teachers. Answer: 两个老师. Why: Before a measure word two is 两, not 二, and people take 个: 两个老师.
- counting-things-q5 (typed): Write in characters: Half are students. Answer: 一半是学生 or 一半是学生。. Why: 一半 is half, and it stands before 是 like any subject: 一半是学生.

## 10. Having and not having (`having`)

Scene: Wang Hong visits Li Ming and they talk about pets and things.

15 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 王红 | 李明，你有没有猫？ | Li Ming, do you have a cat? |
| 2 | 李明 | 没有，我没有猫。我有一只狗。 | No, I don't have a cat. I have a dog. |
| 3 | 王红 | 我有两只猫。 | I have two cats. |
| 4 | 李明 | 两只猫！ | Two cats! |
| 5 | 王红 | 张伟没有猫，他有一只狗。 | Zhang Wei has no cat; he has a dog. |
| 6 | 王红 | 这是你的桌子？ | Is this your desk? |
| 7 | 李明 | 是，这是我的桌子，那是我的椅子。 | Yes, this is my desk, and that is my chair. |
| 8 | 王红 | 这些书是你的？ | Are these books yours? |
| 9 | 李明 | 有的是我的，有的是我同学的。 | Some are mine and some are my classmate's. |
| 10 | 王红 | 这个杯子是你的？ | Is this cup yours? |
| 11 | 李明 | 不是，那个杯子是张伟的。 | No, that cup is Zhang Wei's. |
| 12 | 王红 | 那只狗是你的狗？ | Is that dog your dog? |
| 13 | 李明 | 是，那是我的狗。 | Yes, that is my dog. |
| 14 | 李明 | 王红，你有没有事？ | Wang Hong, do you have anything on? |
| 15 | 王红 | 没有，我没有事。 | No, I have nothing on. |

Questions:

- having-q1 (choice): In the story, what pet does Li Ming have? Options: 一只狗 / 两只狗 / 一只猫 / 两只猫. Answer: 一只狗. Why: Li Ming says 我没有猫。我有一只狗: no cat, one dog. The two cats are Wang Hong's.
- having-q2 (choice): In the story, whose is the cup? Options: Zhang Wei's / Li Ming's / Wang Hong's. Answer: Zhang Wei's. Why: Li Ming says 那个杯子是张伟的: 的 after a name means it is that person's.
- having-q3 (choice): What does Li Ming say about the books? Options: Some are his and some are his classmate's. / They are all his. / None of them are his.. Answer: Some are his and some are his classmate's.. Why: 有的是我的，有的是我同学的: some are mine, some are my classmate's.
- having-q4 (typed): In the story, which animal does Wang Hong have two of? Write the word in characters. Answer: 猫. Why: Wang Hong says 我有两只猫: she has two cats. 只 is the measure word for animals.
- having-q5 (typed): Write in characters: I do not have a dog. Answer: 我没有狗 or 我没有狗。. Why: 有 is negated with 没, never with 不: 我没有狗.

## 11. Family (`family`)

Scene: Wang Hong shows Li Ming a photo of her family.

17 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 这些是你的家人吗？ | Is this your family? |
| 2 | 王红 | 是，这是我爸爸，这是我妈妈。 | Yes, this is my dad, and this is my mum. |
| 3 | 王红 | 我爸爸是老师，妈妈是医生。 | My dad is a teacher, and my mum is a doctor. |
| 4 | 李明 | 这个男孩子是你弟弟吗？ | Is this boy your younger brother? |
| 5 | 王红 | 不是，他是我哥哥的儿子。 | No, he is my older brother's son. |
| 6 | 李明 | 你哥哥有孩子！ | Your older brother has children! |
| 7 | 王红 | 是，他有一个儿子和一个女儿。 | Yes, he has a son and a daughter. |
| 8 | 王红 | 他儿子三岁，女儿五岁。 | His son is three, and his daughter is five. |
| 9 | 李明 | 这个女孩子是你妹妹吗？ | Is this girl your younger sister? |
| 10 | 王红 | 是，她是我妹妹，她十八岁。 | Yes, she is my younger sister; she is eighteen. |
| 11 | 李明 | 她有男朋友吗？ | Does she have a boyfriend? |
| 12 | 王红 | 有，她有男朋友。 | Yes, she has a boyfriend. |
| 13 | 王红 | 你呢？你有没有姐姐？ | And you? Do you have an older sister? |
| 14 | 李明 | 我没有姐姐，我有一个弟弟。 | I don't have an older sister; I have a younger brother. |
| 15 | 李明 | 我弟弟十岁，他还是小朋友。 | My younger brother is ten; he is still a child. |
| 16 | 王红 | 你的家人都好吗？ | Is everyone in your family well? |
| 17 | 李明 | 都很好，谢谢！ | They are all very well, thank you! |

Questions:

- family-q1 (choice): In the story, who is the little boy in the photo? Options: 哥哥的儿子 / 哥哥的弟弟 / 姐姐的儿子 / 姐姐的弟弟. Answer: 哥哥的儿子. Why: Wang Hong says 他是我哥哥的儿子: her older brother's son. 的 links the owner (哥哥) to the person (儿子).
- family-q2 (choice): In the story, how old is Wang Hong's younger sister? Options: 十八岁 / 十岁 / 三岁 / 五岁. Answer: 十八岁. Why: 她是我妹妹，她十八岁: eighteen. Ten is Li Ming's younger brother, and three and five are the brother's children.
- family-q3 (choice): In the story, what does Wang Hong's father do? Options: 老师 / 医生 / 学生. Answer: 老师. Why: 我爸爸是老师，妈妈是医生: the father is a teacher and the mother a doctor.
- family-q4 (typed): In the story, Li Ming has no older sister. Who does he have? Write the word in characters. Answer: 弟弟 or 一个弟弟. Why: Li Ming says 我没有姐姐，我有一个弟弟: a younger brother. 哥哥 is an older brother.
- family-q5 (typed): Write in characters: My mother is a doctor. Answer: 我妈妈是医生 or 我的妈妈是医生 or 妈妈是医生 or 我妈妈是医生。 or 我的妈妈是医生。. Why: 是 joins the person and the job: 我妈妈是医生. With family words 的 is usually left out.

## 12. Days and dates (`days-dates`)

Scene: Li Ming phones Wang Hong to arrange a day to meet.

16 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 喂，王红，你好！ | Hello, Wang Hong! |
| 2 | 王红 | 你好，李明！ | Hello, Li Ming! |
| 3 | 李明 | 今天是几号？ | What is the date today? |
| 4 | 王红 | 今天是十月九号。 | Today is the ninth of October. |
| 5 | 李明 | 今天是星期四吧？ | Today is Thursday, isn't it? |
| 6 | 王红 | 不是，今天是星期五。昨天是星期四。 | No, today is Friday. Yesterday was Thursday. |
| 7 | 李明 | 明天是星期六，我们明天见，好吗？ | Tomorrow is Saturday. Shall we meet tomorrow? |
| 8 | 王红 | 对不起，明天不太好。星期天怎么样？ | Sorry, tomorrow is not so good. How about Sunday? |
| 9 | 李明 | 星期天是几号？ | What date is Sunday? |
| 10 | 王红 | 星期天是十月十一号。 | Sunday is the eleventh of October. |
| 11 | 李明 | 十月十一号？ | The eleventh of October? |
| 12 | 李明 | 我们是去年十月十一号认识的！ | We met on the eleventh of October last year! |
| 13 | 王红 | 是！去年十月十一号是星期六。 | Yes! Last year the eleventh of October was a Saturday. |
| 14 | 李明 | 今年十月十一号是星期天。 | This year the eleventh of October is a Sunday. |
| 15 | 王红 | 好，我们星期天见！ | Good, let's meet on Sunday! |
| 16 | 李明 | 星期天见！ | See you on Sunday! |

Questions:

- days-dates-q1 (choice): In the story, what is the date today? Options: 十月九号 / 十月十号 / 十月十一号 / 九月十号. Answer: 十月九号. Why: Wang Hong says 今天是十月九号: the month (十月, October) comes before the day (九号).
- days-dates-q2 (choice): In the story, on which day do they decide to meet? Options: 星期天 / 星期六 / 星期五 / 星期四. Answer: 星期天. Why: Saturday (星期六) is not so good for Wang Hong, so they meet on Sunday: 我们星期天见.
- days-dates-q3 (choice): In the story, when did Li Ming and Wang Hong meet for the first time? Options: 去年 / 今年 / 明年. Answer: 去年. Why: Li Ming says 我们是去年十月十一号认识的: last year. 今年 is this year and 明年 next year.
- days-dates-q4 (typed): Write in characters: Yesterday was Wednesday. Answer: 昨天是星期三 or 昨天星期三 or 昨天是星期三。 or 昨天星期三。. Why: 昨天 is yesterday, and the weekdays count from Monday: 星期一, 星期二, 星期三.

## 13. Clock time (`clock-time`)

Scene: Li Ming and Wang Hong set a time to meet; Wang Hong is late.

15 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 喂，王红！星期天我们什么时候见？ | Hello, Wang Hong! When shall we meet on Sunday? |
| 2 | 王红 | 十点，好吗？ | Ten o'clock, OK? |
| 3 | 李明 | 十点不太好。十点半怎么样？ | Ten is not so good. How about half past ten? |
| 4 | 王红 | 好，这个时间很好。十点半见！ | Good, that time is fine. See you at half past ten! |
| 5 |  | 星期天。现在是十点半。 | Sunday. It is half past ten now. |
| 6 | 李明 | 现在十点四十分，王红呢？ | It is ten forty now. Where is Wang Hong? |
| 7 |  | 现在是十点五十分。 | Now it is ten fifty. |
| 8 | 李明 | 喂，王红！现在是十点五十分！ | Hello, Wang Hong! It's ten fifty now! |
| 9 | 王红 | 对不起！五分钟，好吗？ | Sorry! Five minutes, OK? |
| 10 | 李明 | 好，没关系。 | OK, never mind. |
| 11 |  | 现在是十一点。 | Now it is eleven o'clock. |
| 12 | 王红 | 李明！对不起，对不起！ | Li Ming! Sorry, sorry! |
| 13 | 李明 | 没事。半小时，没关系！ | It's nothing. Half an hour, never mind! |
| 14 | 王红 | 谢谢你！你真好！ | Thank you! You are so kind! |
| 15 | 李明 | 不客气。我们是朋友！ | You're welcome. We are friends! |

Questions:

- clock-time-q1 (choice): In the story, at what time do they agree to meet? Options: 十点半 / 十点 / 十一点 / 十一点半. Answer: 十点半. Why: Wang Hong first says 十点, Li Ming asks for 十点半 (half past ten), and she agrees: 十点半见.
- clock-time-q2 (choice): In the story, at what time does Wang Hong arrive? Options: 十一点 / 十点半 / 十点五十分 / 十点五分. Answer: 十一点. Why: At 十点五十分 Li Ming phones her, and she arrives when 现在是十一点: eleven o'clock.
- clock-time-q3 (choice): How much time does Wang Hong ask for on the phone? Options: 五分钟 / 五十分钟 / 半小时 / 十分钟. Answer: 五分钟. Why: She says 五分钟，好吗？: five minutes. 分钟 counts minutes, while 分 in 十点五十分 tells the clock time.
- clock-time-q4 (typed): Write in characters: What time is it now? Answer: 现在几点 or 现在是几点 or 现在几点？ or 现在是几点？. Why: 几 asks for the number, so 几点 asks for the hour; 现在 (now) comes first.

## 14. Parts of the day (`parts-of-day`)

Scene: A school day: Li Ming greets his teacher, and he and Wang Hong look for a time to meet.

19 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 星期一早上，七点五十分。 | Monday morning, ten to eight. |
| 2 | 李明 | 老师，早！ | Morning, teacher! |
| 3 | 老师 | 李明，早上好！你今天很早！ | Good morning, Li Ming! You are early today! |
| 4 |  | 现在是中午十二点。 | Now it is twelve noon. |
| 5 | 王红 | 李明，中午好！ | Hi, Li Ming! |
| 6 | 王红 | 我们明天见，好吗？ | Shall we meet tomorrow? |
| 7 | 李明 | 好！明天什么时候？ | Sure! When tomorrow? |
| 8 | 王红 | 明天早上六点。 | Tomorrow at six in the morning. |
| 9 | 李明 | 早上六点？很早！ | Six in the morning? That's early! |
| 10 | 王红 | 上午十点怎么样？ | How about ten in the morning? |
| 11 | 李明 | 上午不太好。下午呢？ | The morning is not so good. What about the afternoon? |
| 12 | 王红 | 下午不太好。晚上呢？ | The afternoon is not so good. What about the evening? |
| 13 | 李明 | 晚上九点很晚。 | Nine in the evening is late. |
| 14 | 王红 | 好，明天中午见，好吗？ | All right, let's meet tomorrow at noon, OK? |
| 15 | 李明 | 好，中午十二点见！ | OK, see you at twelve noon! |
| 16 |  | 晚上十一点。 | Eleven in the evening. |
| 17 | 王红 | 喂，李明，现在很晚，对不起！ | Hello, Li Ming, it's late now, sorry! |
| 18 | 王红 | 明天中午见！ | See you tomorrow at noon! |
| 19 | 李明 | 好，明天见！ | OK, see you tomorrow! |

Questions:

- parts-of-day-q1 (choice): In the story, when do Li Ming and Wang Hong decide to meet? Options: 明天中午 / 明天早上 / 明天晚上 / 明天下午. Answer: 明天中午. Why: Early morning is too early, the morning and the afternoon do not suit, and the evening is late, so they settle on 明天中午: tomorrow at noon.
- parts-of-day-q2 (choice): What does Li Ming think about six in the morning? Options: It is early. / It is late. / It is a good time.. Answer: It is early.. Why: He says 早上六点？很早！: 早 means early. 晚 would be late.
- parts-of-day-q3 (choice): In the story, at what time does Wang Hong phone Li Ming? Options: 晚上十一点 / 晚上九点 / 上午十一点 / 上午九点. Answer: 晚上十一点. Why: The last scene is 晚上十一点, eleven in the evening, and she says 现在很晚: it is late.
- parts-of-day-q4 (typed): Write in characters: Good evening! Answer: 晚上好 or 晚上好！. Why: 晚上 is the evening, and greetings put the time first: 早上好, 中午好, 晚上好.

## 15. Everyday actions (`everyday-actions`)

Scene: Li Ming meets David, who studies Chinese, and invites him to the home he shares with Zhang Wei.

18 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 大卫，你好！你今天做什么？ | Hello, David! What are you doing today? |
| 2 | 大卫 | 我学习汉语。 | I'm studying Chinese. |
| 3 | 李明 | 你和谁学习汉语？ | Who do you study Chinese with? |
| 4 | 大卫 | 我和王老师学习。 | I study with Teacher Wang. |
| 5 | 李明 | 王老师？我认识她！她也是我的老师。 | Teacher Wang? I know her! She is my teacher too. |
| 6 | 大卫 | 你工作吗？ | Do you work? |
| 7 | 李明 | 不工作，我是学生。 | No, I'm a student. |
| 8 | 大卫 | 你和谁住？ | Who do you live with? |
| 9 | 李明 | 我和张伟住，他也是学生。 | I live with Zhang Wei; he is a student too. |
| 10 | 李明 | 你明天晚上来，好吗？我们说汉语！ | Come tomorrow evening, OK? We'll speak Chinese! |
| 11 | 大卫 | 好！我几点去？ | Great! What time shall I come? |
| 12 | 李明 | 晚上七点。 | Seven in the evening. |
| 13 |  | 晚上七点，大卫来了。 | At seven in the evening, David came. |
| 14 | 李明 | 大卫，你看，这是张伟。 | David, look, this is Zhang Wei. |
| 15 | 张伟 | 你好，大卫！很高兴认识你！ | Hello, David! Nice to meet you! |
| 16 | 大卫 | 我也很高兴认识你！ | Nice to meet you too! |
| 17 | 张伟 | 我们说汉语吧！你说，我们听。 | Let's speak Chinese! You talk, and we listen. |
| 18 | 李明 | 大卫，你的汉语很好！ | David, your Chinese is very good! |

Questions:

- everyday-actions-q1 (choice): In the story, what is Zhang Wei? Options: 学生 / 老师 / 医生. Answer: 学生. Why: Li Ming says 我和张伟住，他也是学生: Zhang Wei is a student too. Teacher Wang is the teacher of David and Li Ming.
- everyday-actions-q2 (choice): In the story, who does Li Ming live with? Options: Zhang Wei / David / Teacher Wang. Answer: Zhang Wei. Why: Li Ming says 我和张伟住: 和 is with, and 住 is to live.
- everyday-actions-q3 (choice): In the story, at what time does David come? Options: 晚上七点 / 早上七点 / 晚上十点 / 早上十点. Answer: 晚上七点. Why: Li Ming asks him to come 明天晚上, and the time is 晚上七点: seven in the evening.
- everyday-actions-q4 (typed): In the story, what does David study? Write it in characters. Answer: 汉语 or 中文. Why: David says 我学习汉语: he studies Chinese. 中文 means the same.
- everyday-actions-q5 (typed): Write in characters: He studies Chinese. Answer: 他学习汉语 or 他学习中文 or 他学习汉语。 or 他学习中文。. Why: The verb comes before what is studied: 他学习汉语.
## 16. Daily routine (`daily-routine`)

Scene: Li Ming's Saturday: he gets up late, Wang Hong phones him and comes to find him.

18 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 星期六早上，李明十点起床。 | On Saturday morning Li Ming gets up at ten. |
| 2 |  | 他今天不工作。 | He is not working today. |
| 3 |  | 十点半，王红给他打电话。 | At half past ten Wang Hong phones him. |
| 4 | 王红 | 喂，李明！你正在做什么？ | Hello, Li Ming! What are you doing? |
| 5 | 李明 | 我正在休息。你呢？ | I'm resting. And you? |
| 6 | 王红 | 我正在工作。你今天几点起床？ | I'm working. What time did you get up today? |
| 7 | 李明 | 我今天十点起床。 | Today I got up at ten. |
| 8 | 王红 | 十点？很晚！我早上六点起床。 | Ten? That's late! I get up at six in the morning. |
| 9 | 李明 | 六点？太早了！ | Six? That's too early! |
| 10 | 王红 | 你晚上几点睡觉？ | What time do you go to bed? |
| 11 | 李明 | 我晚上十二点睡觉。 | I go to bed at twelve at night. |
| 12 | 王红 | 太晚了！ | That's too late! |
| 13 | 王红 | 下午我来找你，好吗？ | I'll come and find you this afternoon, OK? |
| 14 | 李明 | 好，你来吧！ | Sure, come on over! |
| 15 |  | 下午三点，李明听见王红叫他。 | At three in the afternoon Li Ming hears Wang Hong call him. |
| 16 |  | 他看见王红，很高兴。 | He sees Wang Hong and is very happy. |
| 17 | 李明 | 王红，请休息一下！ | Wang Hong, have a little rest! |
| 18 | 王红 | 谢谢！ | Thank you! |

Questions:

- daily-routine-q1 (choice): In the story, what time does Li Ming get up? Options: 十点 / 六点 / 十二点 / 三点. Answer: 十点. Why: Li Ming says 我今天十点起床. Six is when Wang Hong gets up, and twelve is when he goes to bed.
- daily-routine-q2 (choice): What is Wang Hong doing when she phones? Options: 工作 / 休息 / 睡觉 / 学习. Answer: 工作. Why: 正在 before a verb says what someone is doing right now: Wang Hong says 我正在工作. Li Ming is the one resting (休息).
- daily-routine-q3 (choice): In the story, when does Li Ming go to bed? Options: 晚上十二点 / 晚上十点 / 早上六点 / 下午三点. Answer: 晚上十二点. Why: He says 我晚上十二点睡觉: twelve at night. 睡觉 is to go to bed.
- daily-routine-q4 (typed): Write in characters: I will call you tomorrow. Answer: 我明天给你打电话 or 明天我给你打电话. Why: 给 and the person come before 打电话: 给你打电话 is to phone you. The time word 明天 goes before or after the subject.

## 17. Food and drink (`food-drink`)

Scene: David has breakfast, then has dumplings with Li Ming and asks what Chinese people eat in the morning.

17 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 早上七点，大卫吃面包和鸡蛋，喝牛奶。 | At seven in the morning David has bread and eggs and drinks milk. |
| 2 |  | 中午，李明来了。 | At noon Li Ming comes over. |
| 3 | 李明 | 大卫，中午我们吃什么？ | David, what shall we eat for lunch? |
| 4 | 大卫 | 我们吃饺子，好吗？ | Shall we have dumplings? |
| 5 | 李明 | 好，我们吃饺子吧！ | Good, let's have dumplings! |
| 6 | 李明 | 你喝茶吗？ | Do you drink tea? |
| 7 | 大卫 | 我不喝茶，我喝水。 | I don't drink tea; I'll have water. |
| 8 | 李明 | 中午你也喝牛奶吗？ | Do you drink milk at noon too? |
| 9 | 大卫 | 不，我早上喝牛奶。 | No, I drink milk in the morning. |
| 10 | 大卫 | 李明，中国人早上吃什么？ | Li Ming, what do Chinese people eat in the morning? |
| 11 | 李明 | 有的人吃包子，有的人吃面条儿。 | Some people eat steamed buns, and some eat noodles. |
| 12 | 李明 | 我早上吃包子，喝茶。 | In the morning I eat steamed buns and drink tea. |
| 13 | 大卫 | 我早上吃面包，喝牛奶。 | In the morning I eat bread and drink milk. |
| 14 | 李明 | 明天早上你来，我们吃包子！ | Come tomorrow morning, and we'll have steamed buns! |
| 15 | 大卫 | 好！谢谢你！ | Great! Thank you! |
| 16 |  | 晚上，大卫吃米饭和菜。 | In the evening David has rice and vegetables. |
| 17 |  | 他也吃了一些水果。 | He also ate some fruit. |

Questions:

- food-drink-q1 (choice): In the story, what does David have in the morning? Options: 面包和鸡蛋 / 包子和茶 / 饺子和水 / 米饭和菜. Answer: 面包和鸡蛋. Why: The story opens with 大卫吃面包和鸡蛋，喝牛奶. Steamed buns and tea are what Li Ming has in the morning.
- food-drink-q2 (choice): In the story, what do Li Ming and David eat at noon? Options: 饺子 / 面条儿 / 包子 / 米饭. Answer: 饺子. Why: David asks 我们吃饺子，好吗？ and Li Ming agrees: 我们吃饺子吧！
- food-drink-q3 (choice): In the story, what does David drink at noon? Options: 水 / 茶 / 牛奶. Answer: 水. Why: He says 我不喝茶，我喝水, and he drinks milk only in the morning.
- food-drink-q4 (typed): Li Ming says some Chinese people eat noodles in the morning. What do the others eat? Write the word in characters. Answer: 包子. Why: 有的人吃包子，有的人吃面条儿: some eat steamed buns (包子), some eat noodles.
- food-drink-q5 (typed): Write in characters: I eat noodles. Answer: 我吃面条儿. Why: The verb 吃 comes before the food: 我吃面条儿.

## 18. Meals and liking (`meals-liking`)

Scene: Wang Hong makes dinner for Zhang Wei and Li Ming.

17 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 星期天晚上，王红做晚饭。 | On Sunday evening Wang Hong makes dinner. |
| 2 |  | 张伟和李明来吃饭。 | Zhang Wei and Li Ming come to eat. |
| 3 | 王红 | 你们喜欢吃什么？ | What do you like to eat? |
| 4 | 张伟 | 我喜欢吃饺子。 | I like dumplings. |
| 5 | 李明 | 我爱吃面条儿。 | I love noodles. |
| 6 | 王红 | 好，我做饺子，也做面条儿。 | Good, I'll make dumplings and noodles too. |
| 7 | 张伟 | 你喜欢做饭吗？ | Do you like cooking? |
| 8 | 王红 | 我很喜欢做饭。 | I like cooking very much. |
| 9 |  | 晚上七点，他们吃晚饭。 | At seven in the evening they have dinner. |
| 10 | 张伟 | 饺子太好吃了！ | The dumplings are delicious! |
| 11 | 李明 | 面条儿也很好吃！ | The noodles are very tasty too! |
| 12 | 王红 | 明天你们来吃早饭吧！ | Come for breakfast tomorrow! |
| 13 | 李明 | 早饭？我们几点来？ | Breakfast? What time shall we come? |
| 14 | 王红 | 早上八点。我做包子。 | Eight in the morning. I'll make steamed buns. |
| 15 | 张伟 | 太好了！我爱吃包子！ | Great! I love steamed buns! |
| 16 | 李明 | 王红，谢谢你请我们吃晚饭！ | Wang Hong, thank you for having us to dinner! |
| 17 | 王红 | 不客气！ | You're welcome! |

Questions:

- meals-liking-q1 (choice): In the story, who makes dinner? Options: Wang Hong / Zhang Wei / Li Ming. Answer: Wang Hong. Why: The story opens with 王红做晚饭: Wang Hong makes dinner, and the two others come to eat.
- meals-liking-q2 (choice): In the story, what does Li Ming love to eat? Options: 面条儿 / 饺子 / 包子 / 米饭. Answer: 面条儿. Why: Li Ming says 我爱吃面条儿. Dumplings and steamed buns are what Zhang Wei likes.
- meals-liking-q3 (choice): What will Wang Hong make for breakfast? Options: 包子 / 饺子 / 面条儿 / 面包. Answer: 包子. Why: For breakfast at eight she says 我做包子: steamed buns.
- meals-liking-q4 (typed): Write in characters: I like cooking. Answer: 我喜欢做饭. Why: 喜欢 comes before what you like doing: 喜欢做饭.

## 19. Wants and abilities (`wants-abilities`)

Scene: David cannot cook and asks Wang Hong if he may watch her make dumplings.

20 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 大卫 | 王红，你会做饺子吗？ | Wang Hong, can you make dumplings? |
| 2 | 王红 | 会，我很会做饺子。 | Yes, I'm good at making dumplings. |
| 3 | 大卫 | 我不会做饭。我能看你做饺子吗？ | I can't cook. Can I watch you make dumplings? |
| 4 | 王红 | 可以！你明天下午来吧。 | Sure! Come tomorrow afternoon. |
| 5 | 大卫 | 三点可以吗？ | Is three o'clock all right? |
| 6 | 王红 | 可以，三点见！ | Yes, see you at three! |
| 7 |  | 星期六下午三点，大卫来了。 | At three on Saturday afternoon David came. |
| 8 | 王红 | 你要喝茶吗？ | Would you like some tea? |
| 9 | 大卫 | 不要，谢谢。我想喝水。 | No, thanks. I'd like water. |
| 10 |  | 王红做饺子，大卫看。 | Wang Hong makes dumplings, and David watches. |
| 11 | 大卫 | 我不知道怎么做。我可以问你吗？ | I don't know how to make them. May I ask you? |
| 12 | 王红 | 可以，你问吧！ | Sure, go ahead and ask! |
| 13 | 大卫 | 我能做吗？ | Can I make some? |
| 14 | 王红 | 能！你做吧。 | Yes! Go ahead. |
| 15 |  | 大卫做了一些饺子。 | David made some dumplings. |
| 16 | 大卫 | 对吗？ | Is this right? |
| 17 | 王红 | 对！很好！ | Right! Very good! |
| 18 |  | 晚上，他们吃饺子。 | In the evening they eat the dumplings. |
| 19 | 大卫 | 我觉得我的饺子很好吃！ | I think my dumplings are very tasty! |
| 20 | 王红 | 我也觉得很好吃！ | I think they are very tasty too! |

Questions:

- wants-abilities-q1 (choice): What does David say about cooking? Options: 我不会做饭 / 我会做饭 / 我不想做饭 / 我想做饭. Answer: 我不会做饭. Why: 会 is can, as a skill that is learned, and 不会 cannot: David cannot cook, so he asks to watch. 想 would be want to.
- wants-abilities-q2 (choice): In the story, at what time does David come? Options: 下午三点 / 下午四点 / 上午十点 / 晚上七点. Answer: 下午三点. Why: David asks 三点可以吗？ and Wang Hong says 可以，三点见！ He comes 星期六下午三点.
- wants-abilities-q3 (choice): In the story, what does David want to drink? Options: 水 / 茶 / 牛奶. Answer: 水. Why: He says 不要，谢谢。我想喝水: no tea, he wants water.
- wants-abilities-q4 (typed): Write in characters: I can speak Chinese. Answer: 我会说汉语 or 我会说中文. Why: Speaking a language is a learned skill, so it takes 会: 我会说汉语.
- wants-abilities-q5 (typed): Write in characters: I want to eat dumplings. Answer: 我想吃饺子 or 我要吃饺子. Why: 想 (want to) comes before the verb: 我想吃饺子.

## 20. Shopping and money (`shopping`)

Scene: Li Ming buys a mobile phone at a shop and bargains.

17 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 星期六上午，李明去买东西。 | On Saturday morning Li Ming goes shopping. |
| 2 | 李明 | 请问，这个手机怎么卖？ | Excuse me, how much is this phone? |
| 3 | 先生 | 这个手机一千八百块。 | This phone is one thousand eight hundred kuai. |
| 4 | 李明 | 一千八百块？太贵了！ | One thousand eight hundred? That's too expensive! |
| 5 | 先生 | 那个手机便宜，九百块。 | That phone is cheap: nine hundred kuai. |
| 6 | 李明 | 九百块，可以。那个电脑多少钱？ | Nine hundred is fine. How much is that computer? |
| 7 | 先生 | 那个电脑五千块。 | That computer is five thousand kuai. |
| 8 | 李明 | 我不要电脑，我要那个手机。 | I don't want a computer; I want that phone. |
| 9 | 先生 | 好！九百块。 | Good! Nine hundred kuai. |
| 10 | 李明 | 八百块，可以吗？ | Would eight hundred be all right? |
| 11 | 先生 | 八百五十块吧。 | Let's say eight hundred and fifty. |
| 12 | 李明 | 好，我买了！ | OK, I'll take it! |
| 13 |  | 李明买了那个手机。 | Li Ming bought that phone. |
| 14 |  | 他还想买衣服。 | He also wants to buy clothes. |
| 15 | 李明 | 你们卖衣服吗？ | Do you sell clothes? |
| 16 | 先生 | 不卖。我们卖手机、电脑和电视。 | No. We sell phones, computers and televisions. |
| 17 | 李明 | 好，谢谢！再见！ | OK, thank you! Goodbye! |

Questions:

- shopping-q1 (choice): In the story, how much is the first phone? Options: 一千八百块 / 九百块 / 八百五十块 / 五千块. Answer: 一千八百块. Why: 这个手机一千八百块: one thousand eight hundred kuai, too expensive for Li Ming. Five thousand is the computer.
- shopping-q2 (choice): How much does Li Ming pay for his phone in the end? Options: 八百五十块 / 八百块 / 九百块 / 一千八百块. Answer: 八百五十块. Why: Li Ming offers 八百块, the seller says 八百五十块吧, and Li Ming says 好，我买了.
- shopping-q3 (choice): Why does Li Ming not take the first phone? Options: It is too expensive. / It is too cheap. / It is too old.. Answer: It is too expensive.. Why: He says 太贵了: 贵 is expensive, and 太……了 is too. Cheap would be 便宜.
- shopping-q4 (typed): Write in characters: I want to buy a phone. Answer: 我想买手机 or 我要买手机. Why: 想 or 要 comes before 买, and the thing bought comes after it: 我想买手机.
- shopping-q5 (typed): Write in characters: How much is this computer? Answer: 这个电脑多少钱 or 这个电脑怎么卖 or 这个电脑多少钱？ or 这个电脑怎么卖？. Why: 多少钱 asks the price and comes after the thing: 这个电脑多少钱？ 怎么卖 is also used in shops.

## 21. Places in town (`places-town`)

Scene: Li Ming shows David the town, then has him home for dinner.

20 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 星期六上午，李明和大卫去买东西。 | On Saturday morning Li Ming and David go shopping. |
| 2 | 大卫 | 李明，那是什么？ | Li Ming, what is that? |
| 3 | 李明 | 那是医院。我妈妈是那个医院的医生。 | That is a hospital. My mother is a doctor at that hospital. |
| 4 | 大卫 | 这是什么店？ | What shop is this? |
| 5 | 李明 | 这是书店。你想买书吗？ | This is a bookshop. Do you want to buy a book? |
| 6 | 大卫 | 想！我想买汉语书。 | Yes! I want to buy Chinese books. |
| 7 |  | 他们去书店，大卫买了两本汉语书。 | They go into the bookshop, and David buys two Chinese books. |
| 8 | 李明 | 你还要买什么？ | What else do you want to buy? |
| 9 | 大卫 | 我要买一些水果和牛奶。 | I want to buy some fruit and milk. |
| 10 | 李明 | 好，我们去超市吧！ | OK, let's go to the supermarket! |
| 11 |  | 超市的东西很便宜。 | Things at the supermarket are cheap. |
| 12 | 大卫 | 下午我们去电影院，好吗？ | Shall we go to the cinema this afternoon? |
| 13 | 李明 | 好！晚上你来我家吃饭吧！ | Sure! And come to my home for dinner this evening! |
| 14 | 大卫 | 谢谢！你家有几口人？ | Thank you! How many people are there in your family? |
| 15 | 李明 | 我家有四口人：爸爸、妈妈、妹妹和我。 | There are four of us: my dad, my mum, my younger sister and me. |
| 16 |  | 晚上，大卫来了。 | In the evening David comes over. |
| 17 | 李明 | 这是我的房间。 | This is my room. |
| 18 | 大卫 | 这些书都是你的吗？ | Are all these books yours? |
| 19 | 李明 | 有的是我的，有的是我妹妹的。 | Some are mine and some are my younger sister's. |
| 20 | 妈妈 | 吃饭了！ | Dinner is ready! |

Questions:

- places-town-q1 (choice): In the story, where does Li Ming's mother work? Options: 医院 / 学校 / 书店 / 超市. Answer: 医院. Why: Li Ming says 我妈妈是那个医院的医生: she is a doctor at that hospital.
- places-town-q2 (choice): In the story, how many books does David buy? Options: 两本 / 一本 / 三本 / 四本. Answer: 两本. Why: 大卫买了两本汉语书: two (两) books; 本 is the measure word for books.
- places-town-q3 (choice): Where do they go to buy fruit and milk? Options: 超市 / 书店 / 饭店 / 医院. Answer: 超市. Why: David wants 水果和牛奶, and Li Ming says 我们去超市吧: the supermarket.
- places-town-q4 (choice): How many people are there in Li Ming's family? Options: 四口人 / 三口人 / 五口人 / 两口人. Answer: 四口人. Why: 我家有四口人: his dad, mum, younger sister and himself. 口 counts the people of a family.
- places-town-q5 (typed): Write in characters: I want to go to the cinema. Answer: 我想去电影院 or 我要去电影院. Why: 去 comes before the place: 去电影院, and 想 (want to) before 去.

## 22. Where things are (`where-things-are`)

Scene: Zhang Wei looks for his cat; later his older sister phones from abroad.

17 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 星期天早上，张伟找他的猫。 | On Sunday morning Zhang Wei looks for his cat. |
| 2 | 张伟 | 妈妈，猫在哪儿？ | Mum, where is the cat? |
| 3 | 妈妈 | 不在房间里吗？ | Isn't it in your room? |
| 4 | 张伟 | 房间里没有。 | It's not in the room. |
| 5 | 妈妈 | 桌子下呢？ | What about under the table? |
| 6 | 张伟 | 桌子下也没有。 | It's not under the table either. |
| 7 | 妈妈 | 椅子上呢？ | And on the chair? |
| 8 | 张伟 | 椅子上有我的书，没有猫。 | My books are on the chair, but no cat. |
| 9 | 爸爸 | 张伟，你的猫在我的房间里！ | Zhang Wei, your cat is in my room! |
| 10 |  | 猫在爸爸的椅子上睡觉。 | The cat is asleep on Dad's chair. |
| 11 | 张伟 | 我看见你了！ | I can see you! |
| 12 |  | 中午，张伟的姐姐给他打电话。 | At noon Zhang Wei's older sister phones him. |
| 13 |  | 他姐姐在国外工作。 | His older sister works abroad. |
| 14 | 张伟 | 姐姐，你在哪儿？ | Sister, where are you? |
| 15 | 姐姐 | 我在饭店吃午饭。你呢？ | I'm having lunch at a restaurant. And you? |
| 16 | 张伟 | 我在家，猫在我的桌子上。 | I'm at home, and the cat is on my desk. |
| 17 | 姐姐 | 我想你，也想你的猫！ | I miss you, and I miss your cat too! |

Questions:

- where-things-are-q1 (choice): Where is the cat sleeping when Zhang Wei finds it? Options: 椅子上 / 椅子下 / 桌子上 / 桌子下. Answer: 椅子上. Why: 猫在爸爸的椅子上睡觉: on Dad's chair. 上 is on and 下 is under.
- where-things-are-q2 (choice): In the story, where does Zhang Wei's older sister work? Options: In another country / In China / In a restaurant. Answer: In another country. Why: 他姐姐在国外工作: 国外 is abroad. She is only having lunch in a restaurant.
- where-things-are-q3 (choice): What does Zhang Wei find on the chair in his room? Options: 书 / 猫 / 手机 / 杯子. Answer: 书. Why: He says 椅子上有我的书，没有猫: his books, not the cat.
- where-things-are-q4 (typed): Write in characters: Where is the school? Answer: 学校在哪儿 or 学校在哪里 or 学校在哪儿？ or 学校在哪里？. Why: The thing comes first, then 在, then the place or 哪儿 to ask for it: 学校在哪儿？
- where-things-are-q5 (typed): Write in characters: The book is on the table. Answer: 书在桌子上. Why: The thing, then 在, then the place: 书在桌子上. 上 goes after the place word.

## 23. Here, there and sides (`here-there`)

Scene: David asks the way to the bookshop and meets Wang Hong there.

17 lines, 4 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 大卫 | 请问，书店在哪儿？ | Excuse me, where is the bookshop? |
| 2 | 女士 | 书店在那边。 | The bookshop is over there. |
| 3 | 大卫 | 那边？是学校后面吗？ | Over there? Is it behind the school? |
| 4 | 女士 | 不是，书店在学校前面。 | No, the bookshop is in front of the school. |
| 5 | 大卫 | 谢谢！ | Thank you! |
| 6 | 女士 | 不客气。 | You're welcome. |
| 7 |  | 大卫在书店前面看见了王红。 | In front of the bookshop David sees Wang Hong. |
| 8 | 王红 | 大卫！你也来这儿买书？ | David! Are you here to buy books too? |
| 9 | 大卫 | 是，我想买汉语书。这里有吗？ | Yes, I want to buy Chinese books. Do they have any here? |
| 10 | 王红 | 有，汉语书在里面，在后面的桌子上。 | Yes, the Chinese books are inside, on the table at the back. |
| 11 |  | 他们去书店里面。 | They go into the bookshop. |
| 12 | 大卫 | 这些书都是汉语书吗？ | Are these books all Chinese books? |
| 13 | 王红 | 上面的是汉语书，下面的不是。 | The ones on top are Chinese books; the ones below are not. |
| 14 | 大卫 | 好，我买一本。 | Good, I'll buy one. |
| 15 | 王红 | 好！你买了书，我们去外边喝茶吧。 | Good! When you've bought the book, let's go out for tea. |
| 16 | 大卫 | 好！那边有一个饭店，我们去那儿吧。 | Great! There is a restaurant over there; let's go there. |
| 17 |  | 他们在那儿喝茶。 | They have tea there. |

Questions:

- here-there-q1 (choice): In the story, where is the bookshop? Options: 学校前面 / 学校后面 / 学校里面 / 学校外边. Answer: 学校前面. Why: David guesses 学校后面, but the lady says 不是，书店在学校前面: in front of the school.
- here-there-q2 (choice): In the story, where are the Chinese books? Options: 后面的桌子上 / 前面的桌子上 / 后面的桌子下 / 前面的桌子下. Answer: 后面的桌子上. Why: Wang Hong says they are 在后面的桌子上: on the table at the back.
- here-there-q3 (choice): Which books are Chinese books? Options: 上面的 / 下面的 / 外边的. Answer: 上面的. Why: 上面的是汉语书，下面的不是: the ones on top. 上面 is on top and 下面 below.
- here-there-q4 (typed): Write in characters: The school is over there. Answer: 学校在那边 or 学校在那儿 or 学校在那里 or 学校在那边。 or 学校在那儿。 or 学校在那里。. Why: The place word 那边 (or 那儿, 那里) comes after 在: 学校在那边.

## 24. Getting around (`getting-around`)

Scene: Li Ming's father cannot drive him to school, so he takes a taxi; his mother picks him up.

19 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 爸爸，我们几点去学校？ | Dad, what time are we going to school? |
| 2 | 爸爸 | 七点四十，你坐我的车去。 | At seven forty; you'll go in my car. |
| 3 |  | 七点四十分，爸爸的车不能开了。 | At seven forty, Dad's car won't drive. |
| 4 | 爸爸 | 车不能开了！你坐出租车去学校吧。 | The car won't go! Take a taxi to school. |
| 5 |  | 李明在外边找出租车。 | Li Ming looks for a taxi outside. |
| 6 |  | 出租车来了。 | A taxi comes. |
| 7 | 李明 | 你好！我去学校。 | Hello! To the school, please. |
| 8 |  | 开车的先生问：“哪个学校？” | The driver asks, "Which school?" |
| 9 | 李明 | 医院前面的那个学校。 | The school in front of the hospital. |
| 10 |  | 先生说：“好，二十分钟到。” | The driver says, "OK, we'll be there in twenty minutes." |
| 11 |  | 八点二十分，李明到了学校。 | At eight twenty Li Ming arrived at school. |
| 12 | 老师 | 李明，你今天怎么坐出租车来了？ | Li Ming, why did you come by taxi today? |
| 13 | 李明 | 爸爸的车不能开了。 | Dad's car won't drive. |
| 14 | 老师 | 没关系。晚上你怎么回家？ | Never mind. How will you get home this evening? |
| 15 | 李明 | 我妈妈开车来学校，我坐她的车回家。 | My mum is driving to school, and I'll go home in her car. |
| 16 |  | 晚上，妈妈开车到了学校。 | In the evening Mum drove to the school. |
| 17 | 妈妈 | 李明，我们回家吧！ | Li Ming, let's go home! |
| 18 | 李明 | 好！明天我也坐你的车，可以吗？ | OK! Can I come in your car tomorrow too? |
| 19 | 妈妈 | 可以！ | Of course! |

Questions:

- getting-around-q1 (choice): In the story, how does Li Ming get to school? Options: 坐出租车 / 坐火车 / 坐飞机 / 开车. Answer: 坐出租车. Why: Dad's car will not drive, so he says 你坐出租车去学校吧. 坐 is used for riding in a vehicle.
- getting-around-q2 (choice): In the story, when does Li Ming arrive at school? Options: 八点二十分 / 七点四十分 / 八点 / 八点四十分. Answer: 八点二十分. Why: 八点二十分，李明到了学校: 到 is to arrive. Seven forty is when they wanted to leave.
- getting-around-q3 (choice): Who takes Li Ming home in the evening? Options: His mother / His father / His teacher. Answer: His mother. Why: Li Ming says 我妈妈开车来学校，我坐她的车回家: his mother drives him home.
- getting-around-q4 (typed): Write in characters: I take the train to school. Answer: 我坐火车去学校. Why: How you go comes before where you go: 坐火车 + 去学校.
- getting-around-q5 (typed): Write in characters: He arrives home at six. Answer: 他六点到家 or 他六点到家了 or 他六点回家. Why: The time comes before the verb: 他六点到家. 到家 is to arrive home.

## 25. Schools and school years (`school-years`)

Scene: Li Ming and Wang Hong talk about the schools of her family and their own plans.

16 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 | 李明 | 王红，你妹妹上学了吗？ | Wang Hong, does your younger sister go to school yet? |
| 2 | 王红 | 上学了，她是小学生。 | Yes, she does; she is a primary school pupil. |
| 3 | 李明 | 她在哪个小学上学？ | Which primary school does she go to? |
| 4 | 王红 | 她在我们家前面的小学上学。 | She goes to the primary school in front of our home. |
| 5 | 李明 | 你哥哥呢？ | And your older brother? |
| 6 | 王红 | 我哥哥是大学生，他在大学学电脑。 | My older brother is a university student; he studies computing at university. |
| 7 | 李明 | 他的大学在哪儿？ | Where is his university? |
| 8 | 王红 | 他的大学在国外，他坐飞机去。 | His university is abroad; he goes there by plane. |
| 9 | 李明 | 你呢？你是中学生吧？ | And you? You're at secondary school, aren't you? |
| 10 | 王红 | 是，我是中学生，你也是！ | Yes, I'm a secondary school student, and so are you! |
| 11 | 李明 | 对！我们是同学。 | Right! We're classmates. |
| 12 | 王红 | 明年你想上大学吗？ | Do you want to go to university next year? |
| 13 | 李明 | 想！我想学电脑。 | Yes! I want to study computing. |
| 14 | 王红 | 我也想上大学，我想做老师。 | I want to go to university too; I want to be a teacher. |
| 15 | 李明 | 你会是一个好老师！ | You'll be a good teacher! |
| 16 | 王红 | 谢谢！我们现在去上学吧！ | Thank you! Let's go to school now! |

Questions:

- school-years-q1 (choice): In the story, what is Wang Hong's younger sister? Options: 小学生 / 中学生 / 大学生. Answer: 小学生. Why: 她是小学生: a primary school pupil (小学 is primary school). Wang Hong and Li Ming are secondary school students, and the brother is at university.
- school-years-q2 (choice): How does Wang Hong's older brother go to his university? Options: 坐飞机 / 坐火车 / 开车 / 坐出租车. Answer: 坐飞机. Why: His university is abroad: 他坐飞机去, he goes by plane.
- school-years-q3 (choice): What does Li Ming want to study at university? Options: Computing / Chinese / Medicine. Answer: Computing. Why: He says 我想学电脑: computing. Wang Hong wants to be a teacher.
- school-years-q4 (choice): What does Wang Hong want to be? Options: 老师 / 医生 / 学生. Answer: 老师. Why: 我想做老师: she wants to be a teacher.
- school-years-q5 (typed): Write in characters: My younger brother is a primary school pupil. Answer: 我弟弟是小学生 or 我的弟弟是小学生. Why: 是 joins the person and what they are: 我弟弟是小学生.

## 26. Class, reading and writing (`class-writing`)

Scene: David's Chinese class: reading and writing characters.

18 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 星期一上午九点，大卫上汉语课。 | On Monday at nine in the morning David has Chinese class. |
| 2 | 老师 | 同学们好！今天我们学写汉字。 | Hello, everyone! Today we will learn to write characters. |
| 3 | 老师 | 请大家看，这个字怎么读？ | Everyone, please look: how do you read this character? |
| 4 | 大卫 | 这是“人”字。 | This is the character 人 (rén). |
| 5 | 老师 | 对！你们会写吗？ | Right! Can you write it? |
| 6 | 大卫 | 我会读，我不会写。 | I can read it, but I can't write it. |
| 7 | 老师 | 没关系，你看我写。 | Never mind, watch me write it. |
| 8 |  | 老师写了三个字：人、口、日。 | The teacher wrote three characters: 人, 口 and 日. |
| 9 | 老师 | 大家写一下。 | Everyone, write them. |
| 10 |  | 大卫写了十遍。 | David wrote them ten times. |
| 11 | 大卫 | 老师，我有一个问题，可以问吗？ | Teacher, I have a question. May I ask? |
| 12 | 老师 | 你问吧。 | Go ahead and ask. |
| 13 | 大卫 | 这个字我写对了吗？ | Did I write this character right? |
| 14 | 老师 | 对，很好！ | Yes, very good! |
| 15 |  | 十点半，下课了。 | At half past ten class is over. |
| 16 |  | 下课后，大卫去书店买书。 | After class David goes to the bookshop to buy books. |
| 17 |  | 晚上，他在家读书，写汉字。 | In the evening he reads and writes characters at home. |
| 18 | 大卫 | 我喜欢写汉字！ | I like writing characters! |

Questions:

- class-writing-q1 (choice): In the story, what time does the class start? Options: 九点 / 十点 / 十点半 / 八点. Answer: 九点. Why: 星期一上午九点，大卫上汉语课: class starts at nine. It ends at half past ten.
- class-writing-q2 (choice): Which characters does the teacher write? Options: 人、口、日 / 人、口、天 / 人、日、天 / 口、日、天. Answer: 人、口、日. Why: 老师写了三个字：人、口、日.
- class-writing-q3 (choice): How many times does David write the characters? Options: 十遍 / 三遍 / 一遍 / 两遍. Answer: 十遍. Why: 大卫写了十遍: 遍 counts how many times something is done from start to end.
- class-writing-q4 (typed): Write in characters: Can you read this character? Answer: 你会读这个字吗 or 这个字你会读吗 or 你会读这个字吗？ or 这个字你会读吗？. Why: 会 (can, a learned skill) comes before 读, and 吗 at the end asks: 你会读这个字吗？
- class-writing-q5 (typed): In the story, what does David like doing? Write it in characters. Answer: 写汉字. Why: He says 我喜欢写汉字: writing Chinese characters.

## 27. Work and leisure (`work-leisure`)

Scene: Wang Hong's father has the weekend off; the family goes to the cinema and to sing.

18 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 王红的爸爸在一个公司上班。 | Wang Hong's father works at a company. |
| 2 |  | 他早上八点上班，下午五点下班。 | He starts work at eight in the morning and finishes at five in the afternoon. |
| 3 |  | 星期五晚上，爸爸下班回家。 | On Friday evening Dad comes home from work. |
| 4 | 爸爸 | 王红，明天是星期六，我不上班。我们去玩吧！ | Wang Hong, tomorrow is Saturday and I'm not working. Let's go out and have fun! |
| 5 | 王红 | 好！我们去哪儿玩？ | Great! Where shall we go? |
| 6 | 爸爸 | 我们去看电影，好吗？ | Shall we go and see a film? |
| 7 | 王红 | 好！看什么电影？ | Yes! What film shall we see? |
| 8 | 爸爸 | 你想看什么电影？ | What film do you want to see? |
| 9 | 王红 | 我想看中国电影。 | I want to see a Chinese film. |
| 10 | 妈妈 | 看了电影，我们去唱歌吧！ | After the film, let's go singing! |
| 11 | 王红 | 太好了！我喜欢唱歌。 | Great! I like singing. |
| 12 |  | 星期六下午，他们看了电影。 | On Saturday afternoon they saw a film. |
| 13 |  | 晚上，他们去唱歌。 | In the evening they went singing. |
| 14 |  | 爸爸唱中国歌，王红也唱。 | Dad sang Chinese songs, and Wang Hong sang too. |
| 15 | 妈妈 | 王红，你觉得今天好玩儿吗？ | Wang Hong, did you have fun today? |
| 16 | 王红 | 非常好玩儿！ | It was great fun! |
| 17 | 爸爸 | 下星期我们再来玩！ | Let's come again next week! |
| 18 | 王红 | 好！谢谢爸爸！ | Great! Thank you, Dad! |

Questions:

- work-leisure-q1 (choice): In the story, when does Wang Hong's father finish work? Options: 下午五点 / 早上八点 / 下午八点 / 早上五点. Answer: 下午五点. Why: 他早上八点上班，下午五点下班: 上班 is to start work and 下班 to finish it.
- work-leisure-q2 (choice): What do they do on Saturday evening? Options: 唱 歌 / 看电影 / 上班 / 吃饭. Answer: 唱 歌. Why: They see the film in the afternoon, and 晚上，他们去唱歌: in the evening they go singing.
- work-leisure-q3 (choice): What film does Wang Hong want to see? Options: 中国电影 / 外国电影 / 电视. Answer: 中国电影. Why: She says 我想看中国电影: a Chinese film.
- work-leisure-q4 (typed): Write in characters: My father works at a company. Answer: 我爸爸在公司上班 or 我爸爸在公司工作 or 我的爸爸在公司上班 or 我的爸爸在公司工作. Why: The place comes with 在 before the verb: 在公司上班.
- work-leisure-q5 (typed): Write in characters: Do you like singing? Answer: 你喜欢唱歌吗 or 你喜欢唱歌吗？. Why: 喜欢 comes before the activity, and 吗 at the end makes the question: 你喜欢唱歌吗？

## 28. Describing (`describing`)

Scene: Wang Hong and her mother buy clothes in a busy shop.

18 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 星期六，商店里的人很多。 | On Saturday the shop is full of people. |
| 2 |  | 王红和妈妈去买衣服。 | Wang Hong and her mother go to buy clothes. |
| 3 | 妈妈 | 王红，你看，这件衣服很漂亮！ | Wang Hong, look, this is a very pretty top! |
| 4 | 王红 | 这件衣服太大了。我要小的。 | This top is too big. I want a small one. |
| 5 | 妈妈 | 这件小的呢？ | What about this small one? |
| 6 | 王红 | 这件小的很好看！多少钱？ | This small one looks nice! How much is it? |
| 7 |  | 卖衣服的女士说：“三百块。” | The saleswoman says, "Three hundred kuai." |
| 8 | 妈妈 | 三百块？太贵了！ | Three hundred? That's too expensive! |
| 9 |  | 女士说：“这件衣服是新的，不贵。” | The saleswoman says, "This one is new; it's not expensive." |
| 10 | 王红 | 那件呢？ | And that one? |
| 11 |  | 女士说：“那件衣服一百块，很便宜。” | The saleswoman says, "That one is a hundred kuai; it's cheap." |
| 12 | 王红 | 那件衣服不好看。我要这件新的。 | That one doesn't look nice. I want this new one. |
| 13 | 妈妈 | 好吧，我们买这件。 | All right, we'll buy this one. |
| 14 |  | 卖衣服的女士很忙。 | The saleswoman is very busy. |
| 15 | 王红 | 妈妈，你不买衣服吗？ | Mum, aren't you buying any clothes? |
| 16 | 妈妈 | 我的衣服很多，我不买。 | I have lots of clothes; I won't buy any. |
| 17 | 王红 | 妈妈，你也买一件吧！你穿这件衣服很好看。 | Mum, buy one too! You look nice in this one. |
| 18 | 妈妈 | 好，我也买一件！ | All right, I'll buy one too! |

Questions:

- describing-q1 (choice): Why does Wang Hong not take the first top? Options: 太大了 / 太小了 / 太贵了. Answer: 太大了. Why: She says 这件衣服太大了。我要小的: it is too big, so she wants a small one.
- describing-q2 (choice): How much is the new top that Wang Hong buys? Options: 三百块 / 一百块 / 两百块. Answer: 三百块. Why: The saleswoman says 三百块 for the small new one. A hundred kuai is the cheap one Wang Hong does not like.
- describing-q3 (choice): What does Wang Hong say about the cheap top? Options: It does not look nice. / It is too big. / It is too expensive.. Answer: It does not look nice.. Why: She says 那件衣服不好看: 好看 is good-looking, and 不 makes it not.
- describing-q4 (choice): Who buys clothes in the end? Options: Wang Hong and her mother / Only Wang Hong / Only her mother. Answer: Wang Hong and her mother. Why: They buy the new top for Wang Hong, and then her mother says 好，我也买一件！
- describing-q5 (typed): Write in characters: This top is very pretty. Answer: 这件衣服很漂亮 or 这件衣服很好看. Why: 件 is the measure word for clothes, and 很 comes before the describing word: 这件衣服很漂亮.

## 29. Weather and health (`weather-health`)

Scene: It snows; Zhang Wei is ill and Li Ming takes him to the doctor.

20 lines, 5 questions.

| # | Speaker | Chinese | English |
|---|---|---|---|
| 1 |  | 今天天气很冷，外边下雪了。 | Today it is very cold, and it is snowing outside. |
| 2 | 李明 | 喂，张伟，今天你去学校吗？ | Hello, Zhang Wei, are you going to school today? |
| 3 | 张伟 | 不去，我生病了。 | No, I'm ill. |
| 4 | 李明 | 你怎么了？ | What's wrong? |
| 5 | 张伟 | 昨天我在外边玩雪，今天病了。 | Yesterday I played in the snow outside, and today I'm ill. |
| 6 | 李明 | 你去医院看病吧！ | Go to the hospital and see a doctor! |
| 7 | 张伟 | 我不想去，外边太冷了。 | I don't want to go; it's too cold outside. |
| 8 | 李明 | 我来你家，我们去医院看病。 | I'll come to your home, and we'll go to the hospital to see a doctor. |
| 9 |  | 李明到了张伟家。 | Li Ming arrived at Zhang Wei's home. |
| 10 |  | 他们去医院看病。 | They went to the hospital to see a doctor. |
| 11 | 医生 | 你生病几天了？ | How many days have you been ill? |
| 12 | 张伟 | 一天。 | One day. |
| 13 | 医生 | 没关系，你的病不是大病。 | Don't worry, your illness is nothing serious. |
| 14 | 医生 | 你要多喝热水，多休息。 | You need to drink lots of hot water and rest a lot. |
| 15 | 张伟 | 谢谢医生！ | Thank you, doctor! |
| 16 |  | 晚上，雪小了。 | In the evening the snow eases. |
| 17 | 李明 | 张伟，你现在怎么样？ | Zhang Wei, how are you now? |
| 18 | 张伟 | 好一点儿了，谢谢你！ | A little better, thank you! |
| 19 | 李明 | 明天不下雪了，天气很好。 | Tomorrow it won't snow any more; the weather will be fine. |
| 20 | 张伟 | 太好了！ | Great! |

Questions:

- weather-health-q1 (choice): What is the weather like today in the story? Options: 下雪 / 下雨 / 很热. Answer: 下雪. Why: 今天天气很冷，外边下雪了: it is cold and snowing. 下雨 would be rain.
- weather-health-q2 (choice): Why is Zhang Wei ill? Options: He played in the snow yesterday. / He did not sleep. / He ate too much.. Answer: He played in the snow yesterday.. Why: He says 昨天我在外边玩雪，今天病了: he played in the snow outside.
- weather-health-q3 (choice): What does the doctor tell Zhang Wei to drink? Options: 热水 / 冷水 / 热茶 / 冷茶. Answer: 热水. Why: 你要多喝热水: lots of hot water. 热 is hot and 冷 is cold.
- weather-health-q4 (choice): How does Zhang Wei feel in the evening? Options: A little better / Worse / The same. Answer: A little better. Why: He says 好一点儿了: 一点儿 after a describing word means a little more so, and 了 marks the change.
- weather-health-q5 (typed): Write in characters: It is raining today. Answer: 今天下雨了 or 今天在下雨 or 今天下雨 or 今天正在下雨. Why: 下雨 is to rain; 了 at the end marks the new situation: 今天下雨了.
