# Notices

DriftLab includes a port of parts of OpenMouse mouse-protocol
(https://github.com/OpenMouse-Project/mouse-protocol), licensed under the
GNU Affero General Public License v3.0: the Endgame Gear K26/W26 model table,
configuration byte offsets, lift-off tables, firmware version decoding and the
read sequence (src/egg.h, src/detect.h).

Because of that port, DriftLab as a whole is distributed under AGPL-3.0
(see LICENSE). If you share DriftLab or a modified version, share its source
under the same license.

Raw Accel (https://github.com/RawAccelOfficial/rawaccel), MIT License,
Copyright (c) 2020 a1xd: DriftLab uses its settings.json key names, its
profile-selection and device-id rules, and its rotation convention; the test
src/test_model.c ports its driver's rotate-carry-truncate loop. DriftLab does
not include or redistribute Raw Accel. Install it from its own Releases page.

The interface follows design guidance from unslop by Damir Sokolovsky
(https://github.com/heydamir/unslop, CC BY 4.0, credit @heydamir) and
ui-ux-pro-max (https://github.com/nextlevelbuilder/ui-ux-pro-max-skill).
No code from either is included.

mingw-w64 headers and import libraries used at build time: see [MINGW-NOTICE.txt](MINGW-NOTICE.txt).

## Raw Accel license

MIT License

Copyright (c) 2020 a1xd

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
