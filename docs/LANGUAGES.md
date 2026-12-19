# Languages

Xiboca speaks English and Brazilian Portuguese. Another language is one text
file: Xiboca finds it by itself and offers it in Settings, System, Language.

## Adding one

1. Copy [languages/template.json](languages/template.json) and name it for the
   language's code: `de.json`, `es.json`, `fr-CA.json`.
2. At the top, write the language's name in the language itself:
   `"language": "Deutsch"`.
3. Fill in the words, on the right of each line:

   ```json
   "Settings": "Einstellungen",
   "Move to {0}": "Nach {0} verschieben",
   ```

   - The left side is what Xiboca looks for: leave it as it is.
   - `{0}` and `{1}` are filled in by Xiboca (a game's name, a number). Keep
     them all, in whatever order the language wants. A line with one missing
     is shown in English.
   - A line left empty is shown in English, so a file can be finished little
     by little.
   - `{0} {1}, {2}` is a date: month, day, year. German would be
     `{1}. {0} {2}`.
   - Keep it about as long as the English. Most lists have one line for it.
4. Copy the file to `/data/xiboca/languages` on the console and open Xiboca
   again.

A file there wins over the one that comes with the app, so a word can be
changed without building anything. The letters drawn are Latin with their
accents, Greek and Cyrillic.

## In the repository

The languages that come with the app are in `assets/languages`.

```bash
tools/languages.py new Deutsch assets/languages/de.json
tools/languages.py update assets/languages/de.json   # after the app's texts change
tools/languages.py check                             # nothing missing (make lint runs it)
HUI_LANGUAGE=de tools/host-snapshots.sh build/de all # look at every screen
```
