# BoardSight verification

Tested December 22, 2026 on Windows 11 build 22000, Core i3-7100U (four logical processors), Intel HD Graphics 620 and one 1366 × 768 display. The build was x64 Release with Visual Studio 2026. Results are local measurements and vary with system load.

## Offline regression suite

Run `ctest --test-dir build -C Release -V` from the project root. The program loads the 11 PNGs in tests/fixtures and compares the board contents against tests/testset-manifest.json. It counts a piece as correct only if type, color and displayed square match and a contour is produced. A missing board loses all its pieces. One image has two boards, including a partially cropped empty one. One has no board.

| Check | Result |
| --- | --- |
| Boards detected | 11 of 11 |
| Extra boards | 0 |
| Correct occupied squares | 244 of 244 |
| Incorrect color or type reported | 0 |
| Empty squares marked | 0 of 460 |
| Additional projected boards | 4 of 4 |
| Correct pieces on projected boards | 128 of 128 |
| Worst projected corner error | 1.3 pixels |

A blank desktop and a synthetic clock/text screen also produced zero boards. This small regression set cannot establish a general false-positive rate. The screenshots come from the same project as the classifier. Chess.com and Lichess were evaluated using screenshots, without logging into or operating the sites.

The projection cases use 800 × 600, 1280 × 720, 1920 × 1080 and 1024 × 768 images with scaling, rotation and projective distortion. Separate assertions check initial confirmation, stationary tracking, in-place quarter rotation, board movement and resizing, a moved knight, partial occlusion and disappearance.

## Generated variety set

`tests/make_variety.py` draws random positions in ten piece designs, on random board colors, sizes and backgrounds, and records the right answer. It needs PySide6. The numbers below come from 240 images (seed 7341) generated after the last change to recognition. "Previous" is the version with 243 of 244 on the regression suite.

| Check | Previous | Current |
| --- | --- | --- |
| Boards found | 230 of 240 | 236 of 240 |
| Boards reported that were not there | 4 | 1 |
| Correct pieces | 86.4% | 98.0% |
| Mean confidence of correct pieces | 0.94 | 0.91 |
| Mean confidence of wrong pieces | 0.81 | 0.54 |
| False boards on 60 generated screens without a board | 1 | 0 |

The weakest design is a small web diagram style (fen2image), where 3 of 24 boards were missed. Some designs reuse artwork from the regression fixtures. The set does not measure accuracy on any particular site.

## Live Windows checks

`capture_check` covers part of the screen with a window of its own. An ordinary screenshot must show that window and the application's capture must not. `live_check` starts a fresh copy of the app and shows a 480 × 480 board on the real desktop. It checks the overlay's position, click-through behavior and piece count, confirms that an ordinary screenshot contains the overlay, and confirms that no overlay pixel lies on a piece. It then moves the window, alternates a knight position, animates a marker, stops, restarts and closes during detection.

Speed was compared by alternating the previous and current versions on the same machine while other programs kept the processor busy. A marker moved across the board on every display refresh. The current version was measured with an overlay that stays outside the squares.

| Three runs each | Previous | Current |
| --- | --- | --- |
| Detection updates per second | 5.1, 12.0, 7.7 | 43.5, 43.0, 44.6 |
| Longest gap between updates | 865, 629, 555 ms | 124, 115, 115 ms |
| Moved piece to new reading, median | 1596, 220, 377 ms | 71, 96, 36 ms |
| Moved window to realigned board, median | 987, 210, 488 ms | 57, 50, 48 ms |
| Application CPU | 12.3, 11.2, 16.1% | 8.5, 9.3, 9.3% |

With piece outlines drawn over the board, as this application does, every reading goes through the filtered capture and runs reached about 26 to 28 updates per second. Time to the first full reading was not consistently better: 0.4 to 2.4 s against 0.7 to 1.1 s.

No second monitor was available. Physical multi-monitor layouts, mixed DPI, resolution changes, exclusive fullscreen and specific third-party desktop chess clients remain unverified. No private desktop captures are saved in the test collection.
