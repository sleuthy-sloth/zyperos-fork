# Translate ZyperOS

Every word a player reads is in one folder, `res/strings/`, in all ten languages. This page says how to fix a translation, how to add a string, and how to see your words on a screen before a handheld shows them.

## Where the words are

Each file in `res/strings/` holds the strings of one screen or one area. A string is a block: its ID, a note for the translator, and one line for each language.

```title="res/strings/language.txt"
[menu.language]
note = A MENU row: the setting that picks the language
en = Language
zh-Hans = 语言
es = Idioma
pt-BR = Idioma
fr = Langue
de = Sprache
ja = 言語
it = Lingua
vi = Ngôn ngữ
ko = 언어
```

English is the source. The ten codes are `en`, `zh-Hans`, `es`, `pt-BR`, `fr`, `de`, `ja`, `it`, `vi` and `ko`.

A count has two forms where the language has them:

```title="A string with a number"
[shelf.games]
note = The home: under a system's name, how many games its shelf has.
en.one = %d game
en.other = %d games
zh-Hans = %d 个游戏
es.one = %d juego
es.other = %d juegos
```

Chinese has no plural, so it has one line.

`%d` and `%s` stand for a number and a text that the launcher puts in. Every language keeps the ones English has, in English's order. Where a language needs another order, number them: `%2$s` and `%1$d`.

## Read the rules first

[res/strings/GLOSSARY.md](../../res/strings/GLOSSARY.md) is short, and every string follows it. It says how each language speaks to the player, which names are never translated (ZyperOS, Diatom, the buttons as printed on the handheld, a system's name), each language's capital letters and punctuation, and the one word each thing has in each language.

One thing has one name everywhere. Change a term in the glossary first, then in every string that uses it.

## Fix a translation

1. Find the string. Search `res/strings/` for the words as the screen shows them.
2. Change the line of your language in its block.
3. Look at it on a screen, and run the check. Both are below.

To see one string in every language:

```sh title="Terminal"
python3 tools/i18n.py --list menu.language
```

```out title="It prints"
[menu.language]  res/strings/language.txt:5
  en     'Language'
  zh-Hans '语言'
  es     'Idioma'
```

## Work in a table

A whole language is easier to review in a table than in more than 90 files. The tool writes one row for each string, with its ID, its English, its note and your language:

```sh title="Terminal"
python3 tools/i18n.py --export de de.tsv
python3 tools/i18n.py --import de de.tsv
```

Open `de.tsv` in a spreadsheet, change the last column, and save it as tab-separated text again. The second command puts the column back into the blocks of `res/strings/`.

## See it on a screen

[Start here](start-here.md) gets the launcher into a window on your computer. From there, one command shows it in a language:

```sh title="Terminal"
tools/desk --lang de
tools/desk --lang en
```

The language stays on the sample card until you change it, so the second line gives English back.

A translation is often longer than its English, and no string is ever cut with an ellipsis. Where a place is too narrow, that place gets a string of its own with a short form that still says the thing. `tools/desk --lang xx` shows a language that does not exist, with every string about 40% longer and in brackets: a text that does not fit there will not fit in a real language.

## Check it

```sh title="Terminal"
make check-strings
```

It takes a few seconds, and it fails when:

- a string lacks a language,
- a translation's `%d` or `%s` differ from the English ones,
- an ID is used in the code and defined nowhere, or defined and used nowhere,
- a character is not in the font that draws it. Chinese and Japanese are drawn from a cut of Noto Sans with only the characters the strings use.

## Add a string

A new string comes with all ten languages, in the same pull request.

1. Put a block in the file of its screen. Its ID is the area, then what it is: `menu.language`.
2. Write a note. The translator sees the note and not the screen, so say where the string shows and what its `%s` holds.
3. Run `make strings`. It writes the IDs to `src/i18n_ids.h` and the File Transfer page's strings to `res/web/i18n/`. Commit both.
4. Use it in the code: `T(S_MENU_LANGUAGE)` in C. On the File Transfer page, a string with the ID `web.name` is `t("name")`.
5. Run `make check-strings`.

You do not speak all ten? Write the ones you can, say in the pull request which ones a speaker has not read, and ask in [the Development channels](ask.md) for a reader.

## Translate these pages

The pages of these docs are written in English, each in its file under `docs/`. Their translations are in `site/i18n/docs/`: one folder for each page, and in it one file for each language, with the English text and its translation.

```json title="site/i18n/docs/frame/de.json"
{
 "Search the docs": "Doku durchsuchen",
 "On this page": "Auf dieser Seite"
}
```

- `site/i18n/docs/frame/` has what every page shows: the names of the books and of the pages, the search, the buttons.
- `site/i18n/docs/home/` has the first page.
- Every other page has the folder of its address. The page at `/docs/contributing/ask/` has `site/i18n/docs/contributing/ask/`.

To fix a translation, change the right side of its row. To translate a text that still shows in English, add a row. The left side is the English text exactly as this prints it:

```sh title="Terminal"
python3 mk/site_docs_i18n.py --source contributing/ask
```

A text keeps what English has between `<` and `>`, and what is inside `<code>`: a link's address, a command, a file's name. `make check-docs` fails when one of them changed.

A text with no translation shows in English, and so does a text whose English changed after it was translated. So a change to an English page needs no change to these files. This lists what a language lacks:

```sh title="Terminal"
python3 mk/site_docs_i18n.py --todo --lang de
```

## A new language

A language is more than a column: the launcher's font must draw it, the glossary needs its terms, and every string needs its line, about 2,500 of them. [Post it on the Board](https://zyperos.com/board/new?kind=idea) first, so that people who speak it can find each other there.

## What comes next

- [Find something to do](find-work.md): the Board has the reports of wrong or missing words.
- [Contributing to ZyperOS](../../CONTRIBUTING.md): what a pull request needs.
