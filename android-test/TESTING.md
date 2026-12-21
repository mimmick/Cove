# Cove Android test builds

These are reconstructed sources. Run Gradle 9.4.1 with Java 21 from this directory. The launcher restores gallery JPEGs from the verified 0.9.36 release during the build. Run bash test-controls.sh and gradle assembleRelease. CI produces unsigned artifacts only.

## Checking the TV

- In Settings open Repository · Versions. Check both catalogs, the installed label, older-version warning and address editor. Leave automatic checks off for manual browsing only.
- Open a series from My List. Move the cursor to the upper edge, select the episode and check Up and Down for episodes, Left and Right for seasons, OK to save and Back to cancel. Check the large next-episode prompt. Confirm that toolbar Down returns to the page.

## Keyboard
- Click the address field with a mouse or press Xbox A in it to reopen the Android keyboard. Check D-pad and A on keys, B to dismiss, mouse typing, then use physical arrows, Backspace, Ctrl+A and Enter. Repeat on a website text field. Check pointer movement resumes after dismissal.
