@REM
@REM  MIT License
@REM 
@REM  Copyright(c) 2025-present MosesChan <moseschanx@gmail.com>
@REM 
@REM  Permission is hereby granted, free of charge, to any person obtaining a copy
@REM  of this software and associated documentation files (the "Software"), to deal
@REM  in the Software without restriction, including without limitation the rights
@REM  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
@REM  copies of the Software, and to permit persons to whom the Software is
@REM  furnished to do so, subject to the following conditions:
@REM  The above copyright notice and this permission notice shall be included in all
@REM  copies or substantial portions of the Software.
@REM  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
@REM  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
@REM  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
@REM  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
@REM  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
@REM  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
@REM  SOFTWARE.
@REM


@REM === Configuration ===
@set DEVICE=STM32F103CB
@set INTERFACE=SWD
@set SPEED=40000
@set FIRMWARE=.\build\release\uf2-dfu.hex

@REM === Flashing Process ===
@(
@echo device %DEVICE%
@echo if %INTERFACE%
@echo speed %SPEED%
@echo r
@echo erase
@echo loadfile %FIRMWARE%
@echo r
@echo g
@echo exit ) | JLink.exe

@REM === Open RTT Log Reader ===
@REM @pwsh -ExecutionPolicy Bypass -File .\Scripts\read_rtt.ps1