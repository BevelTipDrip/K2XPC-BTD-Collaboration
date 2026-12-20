# Languages

PC SETTINGS > LANGUAGE (main menu) changes the language of the game at once and for good; the first start asks for it as on the console,
beginning at the language of Windows. Sixteen: English, French, Italian, German, Spanish, Dutch, Portuguese, Danish, Finnish, Norwegian,
Polish, Swedish, Russian, and Japanese, Traditional Chinese and Korean, which the European and American games do not offer although their
discs hold them. Voices: English, French, Italian, German, Spanish, Polish and Russian; the others have English voices and their own texts and
subtitles. Simplified Chinese and "English_UK" are in the archive but unfinished (placeholders), so they are left out.

## How it works
- The option opens the game's own page `options/languageselect.jsp` and its `gModule:SetLanguage`. Added (port_menu.cpp, edit_language): three more
  languages, rows closer together, a title (LANGUAGE instead of the welcome), a way back, and `gPlayerProfile:SavePlayerProfile()`: without it
  the choice lasted until the game was closed.
- Not in the pause menu: a mission loads its texts and voices when it starts.
- **Japanese** is a folder `Japanese_English` to the engine (Japanese texts, English voices, as on Asian discs); here it is called `Japanese`. The
  engine's name for it (BD95F8) is shortened at the start. Without that the first Japanese page stopped the game
  ("Couldn't find default resource for 'TextureWidgetResource'").
- The menu pages exist once per language. What the port adds to a page is written in the page's language (`text_lang_from` its path), and each
  page reports its language as it opens (`ceTrace("PORTL3")`), so values, key names, hints and the film's menu follow the game's language.
- All our texts are in `runtime/src/port_text.cpp`, one line per text with its 16 languages; `tr("ENGLISH")` gives the one in use. Words that the game has
  as well are the game's. 280 units of room for names of graphics options, 330 for controls, about 180 for values.
- Characters that the game's fonts lack (Cyrillic, Japanese, Korean, Chinese) come from Windows fonts (font.cpp), as from the system's on the console.
- **Hints** that speak of the wireless controller are known by their pictures, which are the same in every language (both hands and both arrows; one
  arrow alone; the right hand alone), not by their words. Only "Tilt the wireless controller" has none and is compared as it is, and the Korean and
  Chinese charge hint, which names the trigger.
- Keys named in the game's language: space, mouse, wheel, arrows. ENTER, ESC, CTRL, SHIFT and the like stay as keyboards print them.

## Checked (16 December 2026)
- `tests/text/run.sh`: every text has 16 languages with the same marks; all 668 hints with pictures in the player's archive: in each language
  exactly the five of the controller are exchanged, for keyboard and for Xbox controller. The hints are read from the player's copy into build/.
- By pictures: all pages of PC SETTINGS in all 16 languages, the choice after a restart, first starts in five languages, the film's menu,
  missions in German, Russian, Korean, Chinese (and Japanese), the pause menu, hints and key caps with mouse and with Xbox prompts. USA copy: first start in Polish.
- `KZ_HINT_TEST="text of port_text.cpp"` shows that text for every hint with a picture; `KZ_HINT_LOG=1` logs hints; `KZ_PAUSE_OUT=FILE` writes the film's menu.
- 17 December 2026: the sniper's two hints (zoom on the wheel, hold the mouse steady) and the charge's "Hold" with the right mouse button in all 16 languages; `tests/text/run.sh` also collects the sniper's text from the archive (700 texts, 230 cases, 0 wrong).
- Not checked: the translations by native speakers; the valve, charge and sniper hints at their places in other languages than English; the launcher is English only.
