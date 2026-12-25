Set fso = CreateObject("Scripting.FileSystemObject")
Set ws = CreateObject("WScript.Shell")
dir = fso.GetParentFolderName(WScript.ScriptFullName) & "\"
ws.Run """" & dir & "tiny_widgets.exe""", 0, False
ws.Run """" & dir & "tiny_pet.exe""", 0, False
ws.Run """" & dir & "tiny_stars.exe""", 0, False
