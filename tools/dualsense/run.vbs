' run.vbs <mode> <tag>: runs run.cmd from this folder with no visible window.
' Meant for an interactive scheduled task (schtasks /IT) so nothing pops up on the desktop.
Set fso = CreateObject("Scripting.FileSystemObject")
dir = fso.GetParentFolderName(WScript.ScriptFullName)
Set sh = CreateObject("WScript.Shell")
sh.Run "cmd /c """ & dir & "\run.cmd"" " & WScript.Arguments(0) & " " & WScript.Arguments(1), 0, True
