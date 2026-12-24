# BoardSight

BoardSight is a local Windows x64 tool for recognizing digital chessboards on a visible desktop. Use Windows 10 version 2004 or newer with Desktop Duplication and desktop composition available. The tested system ran Windows 11.

## Run

Keep the files in the portable folder together. Launch **BoardSight.exe** and click **Start Detection**. Move the small window away from the board or minimize it. Minimized detection continues. **Stop Detection** clears the overlays and releases capture. Closing the window exits the application.

Green lines trace a detected board. Red lines follow the estimated silhouettes of pieces that passed the confidence and stability checks, and leave the pieces themselves uncovered. The optional label checkbox shows uppercase letters for White and lowercase for Black. K means king, Q queen, R rook, B bishop, N knight and P pawn. On sufficiently large boards, square names appear when the application can estimate which side is below. The estimate uses the distribution of pieces, especially pawns. It can be wrong in unusual positions or endgames.

Confidence is the mean of displayed board geometry scores and reported piece probabilities. Use it as an indicator, since it cannot account for missed pieces. Detection FPS counts completed readings in the last second. It drops to zero on a still desktop, because nothing is read again until something changes.

The app reads screen pixels locally. It does not save frames, send them anywhere, inject input, make moves or access chess application processes. It leaves its own windows and overlays out of its own capture only, so a board behind them is still read. Screenshots, recordings and screen sharing show the overlay normally.

## Scope and limitations

- Designed for 2D digital boards with alternating squares and a visible interior grid. For best results keep the board on one display, with a clear view of the corners and pieces. The smallest board tested in the transform series was 240 pixels across.
- Each attached display is processed separately in physical pixel coordinates. A board spanning two monitors may be missed. Only one physical monitor was available for testing.
- Obstructions, animation, heavy texture, low contrast, tiny boards and unconventional pieces can cause missed or incorrect results. Incomplete grids can be inferred from visible crossings. A heavily cropped board is usually suppressed. An empty checkerboard can be visually indistinguishable from an empty chessboard.
- The detector handles planar transforms. Physical 3D sets, steep camera angles, exclusive fullscreen overlays and protected content are outside the tested scope. Capture and topmost overlay availability depend on Windows and the display driver.
- If capture becomes unavailable, the application retries. If model loading fails, check that chess-tiles-v2.onnx is next to the executable and restart detection.

## Implementation

ScreenCapture watches for changes with DXGI Desktop Duplication and copies only the area around known boards. If one of the application's windows covers a board, that area is read through the Magnification API instead, with those windows filtered out. That path takes about one display refresh longer. An overlay that keeps clear of the squares, with a window region cut around them, stays on the fast path.

ApplicationController runs three threads. Capture follows the boards, moves with their windows and pauses while Windows animates one of the application's own windows. Search looks over the whole display for new boards at reduced priority. Recognition reads only the squares that changed. Results reach the interface through a callback.

ChessboardDetector scores alternating sectors around grid intersections, refines their positions, keeps lattices whose crossings alternate like a chessboard, fits a projective grid and tests alternating square colors. A grid that is not upright needs a higher score. If nothing convincing is found, a second pass on a smoothed image looks for hatched print diagrams. BoardGeometry maps the 64 cells through a homography. ChessPieceRecognizer rectifies the board and uses a small ONNX classifier on grayscale tiles. Uncertain squares are read again in several crops. Squares with the same artwork share evidence for the piece type, and brightness is compared across the board to separate White from Black. Basic chess rules, such as one king per side, settle close calls. Confidence is the resulting probability. It also estimates artwork rotation and segments foreground contours. DetectionTracker verifies grid alignment, reuses unchanged classifications, and requires consecutive matching observations for new pieces. OverlayRenderer uses a click-through window with per-pixel transparency for each board.

Inference uses two CPU threads with spinning disabled. OpenCV handles geometry, warping and contours. The GPU handles desktop duplication. This avoids requiring a discrete GPU or a separate accelerator runtime.

## Build from the source folder

Use x64 Visual Studio with Desktop development with C++, a Windows SDK, CMake and PowerShell. The tested versions were Visual Studio 2026 and CMake 4.5. The dependency script verifies checksums and extracts the pinned archives into .deps without running installers.

```powershell
.\tools\dependencies.ps1
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release -V
cmake --install build --config Release --prefix dist/BoardSight
```

The screenshot test runs offline. To test live capture from an interactive Windows desktop, run the following from the source folder. The second test briefly displays a board without taking focus and drives the controls of its own test instance. Keep the primary display unobstructed and free of other boards during this check.

```powershell
.\build\Release\capture_check.exe
.\build\Release\live_check.exe dist\BoardSight\BoardSight.exe
```

## Sources

The [chess-tiles-v2 ONNX weights](https://github.com/scoriiu/fenshot/tree/bd13c283ea591ad985386ba16b9f1ce07ceed37c/packages/fenshot/model) and [test fixtures and labels](https://github.com/scoriiu/fenshot/tree/bd13c283ea591ad985386ba16b9f1ce07ceed37c/packages/fenshot/tests/fixtures) come from the MIT-licensed Fenshot project by Danubian Research AG. See licenses/Fenshot.txt. Screenshots are development fixtures only. The two-board fixture contains a second empty board that the upstream position label omits, which the evaluator counts separately. These are regression cases from the model project. They are not an independent sample of websites.

The portable build includes [OpenCV 4.12](https://github.com/opencv/opencv/releases/tag/4.12.0), [ONNX Runtime 1.23.2](https://www.nuget.org/packages/Microsoft.ML.OnnxRuntime/1.23.2), their notices in licenses and the Microsoft Visual C++ runtime.
