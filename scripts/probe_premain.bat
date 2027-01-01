@echo off
rem Double-click: build probes, time launch->exit x7 each.
setlocal
cd /d "%~dp0.."
git pull
cmake -S . -B build_cmake
cmake --build build_cmake --config Release --target probe_noqt probe_qtcore probe_qtwidgets pixelspy
powershell -NoProfile -Command "$log=@(); foreach($exe in 'probe_noqt','probe_qtcore','probe_qtwidgets'){ $times=@(); 1..7 | ForEach-Object { $sw=[Diagnostics.Stopwatch]::StartNew(); & build_cmake\Release\$exe.exe > $null; $sw.Stop(); $times+=$sw.Elapsed.TotalMilliseconds }; $sorted=$times|Sort-Object; $line=('{0}: median {1:N1} ms  runs {2}' -f $exe,$sorted[3],(($times|ForEach-Object{'{0:N0}' -f $_}) -join ' ')); Write-Host $line; $log+=$line }; $log | Set-Clipboard"
echo Medians on clipboard.
pause
