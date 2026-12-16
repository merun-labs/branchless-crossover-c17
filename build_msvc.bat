@echo off
setlocal
cl /nologo /O2 /std:c17 /W4 /WX branchless_bench.c /Fe:branchless_bench.exe || exit /b 1
branchless_bench.exe || exit /b 1
