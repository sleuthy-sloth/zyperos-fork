# The Board's words in ten languages

The Board speaks ZyperOS's ten languages, with the handheld's codes, terms and
rules: `res/strings/GLOSSARY.md` holds for every string here too (who it says
"you" to, capitals, punctuation, what is never translated). Only the Board's
own words are translated. What people post stays as the Board keeps it, in
English (`src/translate.js`); a visitor's browser translates that if they want.

- `en.json`: English's counts only (`{ "one": ..., "other": ... }`); every
  other English text is its own key, in the code.
- `<code>.json`: a key's text in that language. A count is an object of
  Intl.PluralRules' forms (`one`, `other`, and `many` where the language has
  it); Chinese, Japanese, Vietnamese and Korean need `other` only.
- `{name}` is a value put in by the code: keep each one, move it where the
  sentence needs it. `test/i18n.test.js` fails on a key missing in a file, a
  key no code uses, or a `{value}` lost.
- The keys the code uses, and where: `src/gen/i18n-keys.js`, written by
  `node tools/gen-header.mjs` (`tools/i18n-keys.mjs`).
- The site's header above every page is not in these files: it takes the
  site's own words from `site/i18n/<code>.json` (`HEADER_WORDS`, written by
  `tools/gen-header.mjs`), so it reads the same on the site and the Board.

## Adding a string

1. In the code: `tr("English text")` on a page, `tk("English")` in a table
   (translated where it is shown, `tr(TABLE[x])`), `en("English")` for words
   the Board stores (an item's history, the bell), shown with `trStored()`;
   `T("English")` in `public/board/board.js`. A sentence with a link is one
   key with a `{link}` value, never pieces glued in English's order. A menu
   or row of the handheld the Board names (MENU > About ZyperOS) is the
   handheld's own string, `fw("sysmenu.about")` from `res/strings/`, so it
   reads the same on both.
2. `node tools/gen-header.mjs`, then add the key to all nine files.
3. `npx vitest run`.

## Never translated

ZyperOS, Zyper, Board (the site's name, as on the handheld's Report a Bug
screen), Discord, GitHub, Google, Apple, PortMaster, handheld and board
names, versions, button names (MENU, START...), file names. Posts to the
Discord server's channels stay English, and so do the README's live pictures,
an item's link card, and the MCP tools' texts.

## Terms

The handheld's own words where the Board shows the same thing
(`res/strings/report.txt`, `sysmenu.txt`, `updatepage.txt`), then the Board's.

| English | 简体中文 | Español | Português (Brasil) | Français | Deutsch | 日本語 | Italiano | Tiếng Việt | 한국어 |
|---|---|---|---|---|---|---|---|---|---|
| Report a Bug (report.row) | 报告问题 | Informar un error | Relatar um bug | Signaler un bug | Fehler melden | 不具合を報告 | Segnala un bug | Báo lỗi | 버그 신고 |
| Suggest an Idea (report.idea_row) | 提出建议 | Sugerir una idea | Sugerir uma ideia | Proposer une idée | Idee vorschlagen | アイデアを提案 | Suggerisci un'idea | Đề xuất ý tưởng | 아이디어 제안 |
| Test This Build (report.test_row) | 测试此版本 | Probar esta versión | Testar esta versão | Tester cette version | Diesen Build testen | このビルドをテスト | Prova questa versione | Thử bản này | 이 빌드 테스트 |
| test build (report.test_heading) | 测试版本 | versión de prueba | versão de teste | version de test | Testversion | テストビルド | versione di prova | bản thử nghiệm | 테스트 빌드 |
| Logs (report.logs) | 日志 | Registros | Logs | Journaux | Protokolle | ログ | Log | Nhật ký | 로그 |
| handheld (report.handheld) | 掌机 | consola | console | console | Konsole | 本体 | console | máy | 기기 |
| Sign in (sysmenu.sign_in) | 登录 | Iniciar sesión | Entrar | Se connecter | Anmelden | サインイン | Accedi | Đăng nhập | 로그인 |
| System Update (updatepage.title) | 系统更新 | Actualización del sistema | Atualização do sistema | Mise à jour du système | Systemupdate | システムアップデート | Aggiornamento di sistema | Cập nhật hệ thống | 시스템 업데이트 |
| About ZyperOS (sysmenu.about) | 关于 ZyperOS | Acerca de ZyperOS | Sobre o ZyperOS | À propos de ZyperOS | Über ZyperOS | ZyperOS について | Informazioni su ZyperOS | Giới thiệu ZyperOS | ZyperOS 정보 |
| Language (menu.language) | 语言 | Idioma | Idioma | Langue | Sprache | 言語 | Lingua | Ngôn ngữ | 언어 |
| Bug / Idea (a post's kind) | 问题 / 建议 | Error / Idea | Bug / Ideia | Bug / Idée | Fehler / Idee | 不具合 / アイデア | Bug / Idea | Lỗi / Ý tưởng | 버그 / 아이디어 |
| request (a bug or an idea on the Board) | 反馈 | solicitud | pedido | demande | Eintrag | 投稿 | richiesta | yêu cầu | 요청 |
| New | 新 | Nuevo | Novo | Nouveau | Neu | 新規 | Nuovo | Mới | 신규 |
| Accepted | 已接受 | Aceptado | Aceito | Accepté | Angenommen | 受付済み | Accettato | Đã nhận | 수락됨 |
| In progress | 进行中 | En curso | Em andamento | En cours | In Arbeit | 対応中 | In corso | Đang làm | 진행 중 |
| Ready to test | 待测试 | Listo para probar | Pronto para testar | Prêt à tester | Bereit zum Testen | テスト可能 | Pronto da provare | Sẵn sàng thử | 테스트 가능 |
| Released | 已发布 | Publicado | Lançado | Publié | Veröffentlicht | リリース済み | Rilasciato | Đã phát hành | 출시됨 |
| Closed / Merged | 已关闭 / 已合并 | Cerrado / Fusionado | Fechado / Mesclado | Fermé / Fusionné | Geschlossen / Zusammengeführt | クローズ / 統合済み | Chiuso / Unito | Đã đóng / Đã gộp | 닫힘 / 병합됨 |
| vote (verb / noun) | 投票 / 票 | votar / voto | votar / voto | voter / vote | abstimmen / Stimme | 投票する / 票 | votare / voto | bình chọn / lượt bình chọn | 투표하기 / 표 |
| follow / Following | 关注 / 已关注 | Seguir / Siguiendo | Seguir / Seguindo | Suivre / Suivi | Folgen / Du folgst | フォロー / フォロー中 | Segui / Segui già | Theo dõi / Đang theo dõi | 팔로우 / 팔로우 중 |
| comment | 评论 | comentario | comentário | commentaire | Kommentar | コメント | commento | bình luận | 댓글 |
| Updates (the bell) | 动态 | Novedades | Novidades | Nouveautés | Neuigkeiten | お知らせ | Novità | Cập nhật | 알림 |
| maintainer / developer / moderator | 维护者 / 开发者 / 版主 | mantenedor / desarrollador / moderador | mantenedor / desenvolvedor / moderador | mainteneur / développeur / modérateur | Maintainer / Entwickler / Moderator | メンテナー / 開発者 / モデレーター | manutentore / sviluppatore / moderatore | người bảo trì / nhà phát triển / người kiểm duyệt | 메인테이너 / 개발자 / 모더레이터 |
| claim (take an item to work on it) | 认领 | tomar | assumir | prendre en charge | übernehmen | 担当する | prendere in carico | nhận làm | 맡기 |
