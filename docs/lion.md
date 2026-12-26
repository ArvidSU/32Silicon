# Checking against real 32-bit macOS

The expected outputs in `tests/guest` were first written from documentation. `tests/lion` holds what the same programs print on a real Mac OS X 10.7.5, installed from Apple's own installer in a virtual machine.

- `tools/lion/ask.py NAME...` builds the named test programs, runs them on 10.7.5 and records their output in `tests/lion/NAME.out`.
- `tests/check_lion.py` compares those recordings with the expected outputs. Every difference must be explained in `tests/lion/reasons.txt`, so a change that moves 32Silicon away from real macOS shows up.

The rules of [clean-room.md](clean-room.md) apply: 10.7.5 is only ever asked by running our own programs on it.

## How the programs run there

`tests/build_guest.py`'s programs do not start on real macOS as they are, so `tools/lion/link.py` links their objects again. Each import is bound to the library that exports it, and `tools/lion/start.c` adds the variables that 10.5's `dyld` protocol expects.

Many tests pass bad arguments on purpose, or start something that waits for a click. On real macOS that would end the program and hide every later answer. So each call to macOS goes through a stub that notes the call, and when one crashes, aborts or waits for more than a few seconds, `start.c` prints a line in brackets, makes the call return -6666 and lets the program carry on.

macOS looks at the library versions a program was linked with and keeps old behaviour for old programs. `link.py` writes the 10.6 SDK's versions into each program, so 10.7.5 answers as it would for a program made for 10.6. 32Silicon answers every program that way.

Programs that open windows run one at a time as the front application. All get a scratch home folder.

## What it can't tell

- The processor is emulated and OpenGL is passed to the host, so neither is a reference.
- Real macOS tracks the real mouse. Clicks that a program sends itself are often ignored there.
- 10.7 dropped or changed some things that worked from 10.4 to 10.6.
- A test only covers what it asks. Behaviour that no test program prints is not compared.
- Fonts, languages, screens and devices are those of the two machines, so answers that describe them differ.
- Speed and timing are not compared.

## Where it stands

On 25 December 2026, 758 of the test programs were compared. 29,459 of their 30,925 results are the same as on 10.7.5 (95.3%), and every other result has a reason in `tests/lion/reasons.txt`. When the comparison began it was 5,995 of 8,489 results (71%), with 2,524 results nobody had looked at. 46 results are real differences that are still open; `grep ": open " tests/lion/reasons.txt` lists them.

32Silicon supplies 18,868 functions of the 10.6 system. About 15,750 of them are named in a test. The others are mostly for administration, printing, certificates, cameras, network streaming, and the authors of drivers and codecs.

## Can it be complete?

Not in the strict sense, because of what this comparison can't tell (above). It can get close for what programs really use, and three habits keep it there:

- When a program fails, ask 10.7.5 the same question first, then add the answer as a test.
- Compare whole tables rather than single values: class lists, method types, constants and default settings are cheap to record and find many mistakes at once.
- Run real programs as well. A crash in Grid 2 at launch came from a change that 2,400 tests passed.
