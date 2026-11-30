# Third-party code

The music player's four decoders (plan, decision J), compiled into the engine by `src/engine/decoders.c`. Each is one
file, fetched unchanged from its author's official repository at a pinned commit on 2026-11-29. Each file's git blob id
was checked against that commit's tree on GitHub, and each needs only the C library. None is modified.

| File | Library | Repository | Commit | SHA-256 | Licence (as chosen here) |
|---|---|---|---|---|---|
| `dr_libs/dr_wav.h` | dr_wav 0.14.7 | https://github.com/mackron/dr_libs | `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` | `b5e762adf507b1d7ed02bc479475b5520a80522f32fa8e25701c4279e50f5969` | public domain (Unlicense); MIT-0 the alternative |
| `dr_libs/dr_flac.h` | dr_flac 0.13.5 | https://github.com/mackron/dr_libs | `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` | `bd569c910a7c465e481fd50af84e2871e81e2154e30ac510d98f953cc0d5a546` | public domain (Unlicense); MIT-0 the alternative |
| `dr_libs/dr_mp3.h` | dr_mp3 0.7.5 (based on minimp3) | https://github.com/mackron/dr_libs | `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` | `bd539c0cafee96a73b6075607aa3caae375ca1eda7eeb8479b87b33b16212570` | public domain (Unlicense); MIT-0 the alternative |
| `stb/stb_vorbis.c` | stb_vorbis 1.25 | https://github.com/nothings/stb | `6b5799bae8a1fe3792691ef4b72ae26434c3e799` | `97a8febc738e6a29fafc8d8bc557c7f17ad3db7ba6544485f59395cc6008b764` | public domain (Unlicense); MIT the alternative |

Git blob ids (as `git hash-object` gives them, equal to the trees'): dr_wav.h `d8c4012000cd09804ac318dcefa3396bb0538d74`,
dr_flac.h `2be86c12515d4b5bae83ddcfaa40ccfefb7da81c`, dr_mp3.h `9cd8fcae6cefe6fed2e59960612d199ed539aa2b`,
stb_vorbis.c `ca371fce974f5ace7a050a73a1047f1059546343`.

To fetch them again:

```bash
curl -fLO https://raw.githubusercontent.com/mackron/dr_libs/dfbebc36e7a17a0f9511798c1bd77d96f0e74413/dr_wav.h
```

and the same for `dr_flac.h` and `dr_mp3.h`, and `https://raw.githubusercontent.com/nothings/stb/6b5799bae8a1fe3792691ef4b72ae26434c3e799/stb_vorbis.c`;
then compare each SHA-256 with the table.
