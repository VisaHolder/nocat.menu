@echo off
set "NC_SELF=%~f0"
if not defined NM_QUIET if not defined NM_CONSOLE (start "nocat menu" /min powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command "try { $t=[IO.File]::ReadAllText($env:NC_SELF); Invoke-Expression $t.Substring($t.LastIndexOf('#PS'+'START')) } catch { [void](New-Object -ComObject WScript.Shell).Popup('This file does not open: '+$_.Exception.Message+' Get it again and put it in a normal folder first, not inside a zip.',0,'nocat menu',48) }" & exit /b 0)
title nocat menu
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.File]::ReadAllText($env:NC_SELF); Invoke-Expression $t.Substring($t.LastIndexOf('#PS'+'START'))" & if defined NM_QUIET (call exit /b %%errorlevel%%) else (pause & exit /b)
