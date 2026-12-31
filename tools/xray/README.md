# X-ray of a capture: which solid draws are hidden, where they are, what covers them

2026-12-31, asked by the user. The replay of branch `test/xray` (this PC only): `KZ_MSAA=1 KZ_DRAW_SEEN=1 KZ_XRAY=xray.bin rsxreplay CAPTURE.kzc --height 1080 --loop 50`. It counts the first frame of the capture, draws it again with the
number and the depth of each draw in place of the first colour, then each hidden draw alone. In the folder of xray.bin:

- `py -3.14 xread.py xray.bin`: distances, what covers what; writes xray.pkl for the others.
- `xmargin.py`: how many the culling (hzb) would find with a tight box, by its margins. `xgroups.py`: the same by groups, set by hand for the view of 2026-12-31.
- `xpic.py`: the picture (needs xnorm_1.bmp: the same replay with `--shot xnorm_`). A picture of the game: it stays on this PC.
