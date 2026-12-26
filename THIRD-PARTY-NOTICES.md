# Third-party notices

Parts of this plugin are adapted from other projects. Keep this file next to the plugin when you copy or
ship it.

## Mirror

- Source: https://github.com/MirrorNetworking/Mirror, commit `ff17fbd`
- Used in: `Smoothing` (from `ExponentialMovingAverage`), `NetClock` (from `SnapshotInterpolation` and
  `NetworkClient_TimeInterpolation`), the quality steps of `LinkMeter` (from `ConnectionQuality`) and the idea of
  `SimulatedSocket` (from `LatencySimulation`), all in `Source/OpenPlayCore`. Rewritten in C++ and changed; the
  differences are described in the header of each class.

MIT License

Copyright (c) 2015, Unity Technologies
Copyright (c) 2019, Mischa, Paul, Chris, Robin, Stephen and Contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
