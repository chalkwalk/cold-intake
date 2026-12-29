# Contributing

The game is GPL-3.0; contributions are accepted on those terms. (The two libraries are MIT, each in its own repository.)

1. Read `PRINCIPLES.md`, and the gate at its top, and `GOALS.md`: some things are left out on purpose.
2. Numbers come from a source, cited beside them, or are marked as priors. Read other games for ideas; don't translate their code or copy their constants.
3. No real makers', cars' or circuits' names, badges or likenesses. For a picture, a sound or a model: its licence must allow it here; add it to `THIRDPARTY.md`.
4. For anything larger than a fix, open an issue first.

Most wanted: somebody to try Windows, macOS, a gamepad, a steering wheel, or a telephone, and say what happened.

    cmake -B build && cmake --build build -j4
    tools/run-tests build        # every test, about 3 minutes on 16 threads

Run the tests before you open a pull request. If you changed the drawing, include a picture from before and after (`tools/race-shot`).
