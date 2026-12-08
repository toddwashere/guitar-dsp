# Smoke checklist (every internal build, about 15 minutes)

Use a real iPhone, your guitar, an audio interface and wired headphones. S09 needs the Mac.
Start a results file first: `scripts/qa/new-results.sh smoke --device "<your iPhone>"`.
Skip a row whose feature is not in this build yet, and write "not in build" in Notes.
Source is the plan check the row covers.

| ID | Check | Steps | Expected | Result (pass/fail) | Notes | Source |
|---|---|---|---|---|---|---|
| S01 | Install from TestFlight | Delete the app. Install the new build from TestFlight and open it. | It installs and opens. The version and build match this file. | | | G22.2, F06.2 |
| S02 | First launch and onboarding | On that fresh install, go through every onboarding screen. | Onboarding finishes and you can play. | | | G25.1 |
| S03 | Feedback rule with the speaker | Unplug headphones and interface. Open the app. Then tap "Use the speaker anyway". | Muted with the Talking Pick message. After the tap it plays quietly, with no howl. | | | G25.2 |
| S04 | Feedback rule with headphones | Plug in headphones mid-session, then unplug them. | Sound comes on, then mutes again. | | | G25.3 |
| S05 | Play three kits | Pick three kits from different categories. Play single notes and chords. | Each loads and plays, with no stuck notes or crackles. | | | F05.2, F07.1 |
| S06 | Talk, Sing and Synth | Switch to Talk, type a line in Say and play it. Then try Sing and Synth. | The guitar says the words. Sing and Synth sound as before. | | | F01.1, F07.1 |
| S07 | One rig | Load one factory rig, play, switch it off and on. | The tone changes cleanly, with no crackle. | | | G08-G10.1 |
| S08 | Record and loop | Record a 4-bar chord loop, overdub a bass line and a lead, undo the lead, save. | The loop plays in time. Undo removes only the lead. It saves. | | | G07.1 |
| S09 | Plugin loads in one host | In Logic, insert Guitar Speech on a guitar track and play. | It appears and makes sound. | | | F01.2, G21.1 |
| S10 | No crash | Look back over this run. Check TestFlight and iOS analytics for crash reports. | No crash, freeze or surprise restart. | | | Q06 |
