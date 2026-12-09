#!/bin/sh
# build_render.sh: fetch NeuralAmpModelerCore (MIT, by Steven Atkinson) and build its tools/render, the command-line
# player that runs a .nam capture over a WAV. No cmake: one clang++ (or g++) line. Writes ./NeuralAmpModelerCore and
# ./render. The commit is the one the deluxe model was made with.
set -e
cd "$(dirname "$0")"
COMMIT=91d7a13
if [ ! -d NeuralAmpModelerCore ]; then
    git clone https://github.com/sdatkinson/NeuralAmpModelerCore.git
fi
cd NeuralAmpModelerCore
git checkout -q "$COMMIT"
git submodule update --init --recursive -q
CXX=${CXX:-clang++}
$CXX -std=c++20 -O3 -DNDEBUG -I. -IDependencies/eigen -IDependencies/nlohmann -IDependencies/AudioDSPTools/dsp \
    tools/render.cpp $(find NAM -name '*.cpp') Dependencies/AudioDSPTools/dsp/wav.cpp -o ../render
cd ..
echo "built $(pwd)/render"
