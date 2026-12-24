# Test a build

Before a release, test builds of it go out. You install one, play, and answer a short list of tests on your phone. This page says how to get a test build, how to send your report, and what happens with your answers. You write no code for this.

## 1. Get the test build

The test builds of this page are release candidates. A release candidate's version ends in `-rc` and a number, as in 1.1.3-rc.2.

On the handheld, open **MENU**, then System, then Update Channel, and choose Test. It asks first, with Switch to Test, because a test build may have bugs. System Update then offers the newest test build for your handheld.

- **With no Wi-Fi on the handheld,** ZyperOS Installer on your computer does it: start Flash Drive on the handheld, open the installer, and choose Update over Flash Drive. It copies the version your Update Channel offers.
- **To go back,** set Update Channel to Stable. Stable never offers an older version. So after a test build, the next update is the first release that is newer than it.

Each handheld's channel on [the ZyperOS Discord](ask.md#the-development-channels) says when a test build for it is out.

## 2. Open your tests

The first time a test build starts, it says "This Is a Test Build". Choose Start Testing, or Later.

Later, the tests are in **MENU**, About, Test This Build. It is the first row, and its value is the build's name, for example rc.2. The screen shows a code and three steps:

1. Scan: your tests open.
2. Test, answer on the phone.
3. Back here: I'm Done.

Scan the code with your phone. The Board opens with the list of tests for this build, and with your handheld already filled in.

## 3. Answer each test

Sign in on the Board to answer. Each test has three answers:

| Answer | When |
|---|---|
| OK | You tried it, and it works. |
| Problem | You tried it, and something is wrong. |
| Did not test | You did not try it. This is a fair answer. |

After Problem, the Board asks what went wrong. Write what you did and what you saw. It then shows the bugs that look the same: pick one if it is yours, or "None: a new bug".

Your answers are saved as you go. You can stop, play for a day, and come back. A second handheld gets a report of its own.

## 4. Send it, with your logs

When you finish, go back to Test This Build on the handheld and press **A** for I'm Done.

- **With Wi-Fi on,** choose Send Logs. The logs show which build ran and what you tested.
- **With Wi-Fi off,** the handheld says that the report goes without logs. Choose Send Without, or Not Yet and turn Wi-Fi on first.

The screen then says "Last Step" and shows a new code. Scan it. On the phone, press Review and send, look at the count of your answers, and press Send the report.

## What happens with your answers

- **Each Problem becomes a bug on the Board,** or joins the bug you picked. You follow it, so you hear when it is fixed and in which build.
- **The Board shows the answers to everyone,** by test and by handheld. A test with no answer yet on your handheld is the most useful one to take.
- **Your answers earn bones,** the Board's points for help. They count once your logs show that the build ran on your handheld. A report with no logs counts after a maintainer looked at it.

## Test one fix

You do not need the whole list to help. An item on the Board that says Ready to test has a link to the build that has its fix. If you reported the item, voted for it or follow it, it shows two buttons:

| Button | What it does |
|---|---|
| Works for me | The item counts how many people say it works. |
| Still broken | The item goes back to In progress, and the people who work on it hear so. |

## What comes next

- [Where to ask](ask.md): the channel of your handheld, and what to put in a question.
- [Find something to do](find-work.md): if you want to fix what you found.
