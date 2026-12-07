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
你和谁住 (group 15), and short replies that start with 是 (yes) or 不是 (no).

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
