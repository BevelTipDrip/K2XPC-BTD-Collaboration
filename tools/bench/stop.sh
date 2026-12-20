# ends test games of my own build (build/svc) only; the player's copy is build/rel
powershell -NoProfile -Command "Get-Process kz2 -ErrorAction SilentlyContinue | Where-Object { \$_.Path -like '*build\\svc\\kz2.exe' } | Stop-Process -Force"; sleep 1
