# Maia-3 for Ruby

A small chess program that plays with the published Maia-3 models and is spoken to over UCI. Maia-3 does not
search for the best move. It is a neural network that tells which moves people of a given rating are likely
to play, and how likely the game then ends in a win, a draw or a loss.

The models and the original program are the work of the Computational Social Science Lab at the University of
Toronto:

- Code: https://github.com/CSSLab/maia3
- Paper: "Chessformer: A Unified Architecture for Chess Modeling", https://arxiv.org/abs/2605.19091
- Models: https://huggingface.co/UofTCSSLab

This program is not theirs. It was written for Ruby in C++, so that Python and PyTorch are not needed. It
reads the original model files unchanged, builds the network from them when it starts and calculates with
ONNX Runtime. Its answers were compared with those of the original program for the models 5M and 23M: over
twenty positions and several ratings no probability differed by more than 0.00001.

## Options

| Option | Values | Meaning |
| --- | --- | --- |
| Model | 5M, 23M, 79M | The published models. Larger ones predict people's moves a little better and take longer. |
| Device | Auto, CPU, GPU | What calculates. Auto takes a graphics card if it has memory of its own. |
| Threads | 1 to 64 | Processor threads. |
| SelfElo, OppoElo, Elo | 0 to 5000 | The rating the model is to play at, the opponent's rating, and both at once. Learned from Lichess blitz games of players from about 600 to 2600. |
| Temperature | from 0 | 0 plays the likeliest move, 1 plays every move as often as people do. |
| TopP | 0 to 1 | Draws only from the likeliest moves that together reach this share. |
| MultiPV | 1 to 20 | Moves to report: the chosen one first, then the likeliest others. |
| Look Ahead | 0 to 6 | Half-moves to look ahead before a move is chosen. 0 is Maia-3 as it was published. |
| History | true, false | Whether the network sees the last positions of the game as well as the current one. |
| Seed | from 0 | Makes the draws repeatable. |

`policy` in the info lines is the probability of the move, `wdl` the outlook in thousandths, and `score cp`
the difference between winning and losing in thousandths, as the original program gives it. It is not an
evaluation in pawns.

## Looking ahead

The option Look Ahead is an addition of this program and off unless it is set. The candidates are the moves
people are likely to play, at least two and at most five of them. For each of them the program follows the
likely replies, asks the network about the positions they lead to, and carries the outlook back to the start.
The own side takes the best of its moves there, the opponent replies as people of that rating do. A move then
counts by its probability and by its outlook together, so a move that hardly anyone plays is still not
considered, and Temperature and TopP work as before. `policy` stays the probability of the move, `wdl` is the
outlook after looking ahead, and `seldepth` tells how many half-moves were really looked ahead.

This makes the play much stronger than the rating that was set. The model 5M at 1500 with the likeliest move
scored 78% against itself without looking ahead when it looked one half-move ahead (160 games), 96% with two
(200 games) and 98% with three (200 games). Every half-move takes more time, because the network is asked about
more positions: about 2, 6, 13 and 23 of them for 0, 1, 2 and 3 half-moves.

## Building

The program needs Visual Studio, the packages Microsoft.ML.OnnxRuntime.DirectML 1.23.0 and
Microsoft.AI.DirectML 1.15.4, unpacked, and a folder with the files `maia3-5m.pt`, `maia3-23m.pt` and
`maia3-79m.pt`. Ruby's own build fetches all of this.

    cmake -S . -B build -DMAIA_RUNTIME_DIR=... -DMAIA_DIRECTML_DIR=... -DMAIA_MODELS_DIR=...
    cmake --build build --config Release

The libraries and the models are put beside `maia.exe`, and the source code is packed into
`maia-3-source.zip` in the build folder, to be passed on with the program. With `-DMAIA_TESTS=ON` the program
`maia_check` is built. It compares the answers with those recorded from the original program:

    maia_check <folder with the models> tests/maia3-5m.txt tests/maia3-23m.txt

## License

GNU Affero General Public License, version 3 (LICENSE.txt), the license of Maia-3. As an additional
permission under its section 7, the program may be combined and passed on with ONNX Runtime and DirectML.
