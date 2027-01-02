; The setup file of OpenTTD Together: one page asks where the game goes, then it is laid down, then it can be started. A game that is here already is updated, or put right, where it is.
; make-setup.py lays out the files, writes together-files.nsh and calls makensis with these names:
;   VERSION, SERIAL   what is in it, as in files.txt; VERSION_4 with four numbers; ALWAYS_ON the set that the settings load in every game          NEEDS_MB, NEEDS_GB, FETCH_BYTES   the finished game, and what it fetches at its first start          SIZE_KB   what the list of programs in Windows says
;   OUT   the setup file          STAGE   the folder with the files          FAST   nothing is packed, for a quick try
; Silent: setup.exe /S /D=<folder>. README.md in the folder above has the other words for the command line
Unicode true
!ifdef FAST
SetCompress off
!else
SetCompressor /SOLID lzma
SetCompressorDictSize 64
!endif
SetDateSave off                        ; the same files give the same setup file, whenever it is made
!include LogicLib.nsh
!include nsDialogs.nsh
!include WinMessages.nsh
!include FileFunc.nsh
!include WordFunc.nsh
!include x64.nsh

!define NAME "OpenTTD Together"
!define EXE "openttd-together.exe"
!define EXE_BEFORE "openttd-repaired.exe"       ; its name up to the preview 0.3.1
!define FIRST_SERIAL 10000000           ; the numbers of all versions are above this one, and those of the previews before 1.0 below it
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenTTD-Together"
!define STRIP_WIDTH 1500                ; the picture at the top, as it lies in the file
!define STRIP_HEIGHT 270

Name "${NAME} ${VERSION}"
Caption "${NAME} ${VERSION}"
UninstallCaption "${NAME}"
OutFile "${OUT}"
Icon "${STAGE}/openttd.ico"
UninstallIcon "${STAGE}/openttd.ico"
ChangeUI all "${NSISDIR}\Contrib\UIs\modern.exe"
SetFont "Segoe UI" 9
ManifestDPIAware true
ManifestSupportedOS all
RequestExecutionLevel user             ; the game lies in a folder of the player, so nobody has to be asked for more
AllowRootDirInstall true                                               ; a game of an earlier version may lie right on a drive. A new one gets a folder there, see OwnFolder
BrandingText " "
ShowInstDetails nevershow
ShowUninstDetails nevershow
AutoCloseWindow true
AllowSkipFiles off                     ; a file that cannot be written is tried again, or the setup stops
XPStyle on
VIProductVersion "${VERSION_4}"
VIAddVersionKey ProductName "${NAME}"
VIAddVersionKey ProductVersion "${VERSION}"
VIAddVersionKey FileDescription "Setup of ${NAME}"
VIAddVersionKey FileVersion "${VERSION}"
VIAddVersionKey LegalCopyright "The OpenTTD team, JGR, pulsexlb and others; GPL version 2"

Var Dialog
Var Found          ; the folder of the game that is updated, or nothing
Var FoundName      ; how the player hears of it, such as "Version 1.0" or "The preview 0.7"
Var FoundSerial    ; the number of its version, 0 before 6.2
Var Folders        ; every game that was found, with a "|" behind each
Var Count          ; how many
Var Saves          ; how many saved games lie in the one that is updated
Var Yours          ; what belongs to the player: "settings and your saved games (37)", or only "settings"
Var Folder         ; where a new one goes
Var Room
Var Icon
Var IconState
Var Towns          ; the question about the towns, and whether it is asked at all
Var TownsAsked
Var TownsState
Var Fetch          ; what the game fetches by itself afterwards, in bytes
Var Gone           ; what goes from the disk with an update, in bytes
Var FromOther      ; how many files of the graphics come from the other game
Var FetchSaid
Var Strip
Var BigFont
Var Grey
Var KeepSaves
Var Clock

Page custom UpdatePage UpdateLeave
Page custom NewPage NewLeave
Page instfiles "" FilesShow
Page custom ReadyPage ReadyLeave
UninstPage custom un.RemovePage un.RemoveLeave
UninstPage instfiles "" un.FilesShow
UninstPage custom un.GonePage

; ---------------------------------------------------------------------- the window

!macro StripFile width condition
	${condition}
		File "/oname=$PLUGINSDIR\strip.png" "${STAGE}/strip-${width}.png"
!macroend
!macro WindowInit UN
Function ${UN}WindowInit
	; the picture at the top. The window is made higher by as much as the picture is higher than the empty header of the template.
	InitPluginsDir
	System::Call '*(i, i, i, i) p.r9'
	System::Call 'user32::GetClientRect(p $HWNDPARENT, p r9)'
	System::Call '*$9(i, i, i.r2, i.r3)'                                   ; width and height inside
	IntOp $4 $2 * ${STRIP_HEIGHT}
	IntOp $4 $4 / ${STRIP_WIDTH}                                                      ; height of the picture at this width
	GetDlgItem $0 $HWNDPARENT 1018
	System::Call 'user32::GetWindowRect(p r0, p r9)'
	System::Call 'user32::MapWindowPoints(p 0, p $HWNDPARENT, p r9, i 2)'
	System::Call '*$9(i, i.r5, i, i)'                                      ; where the page begins now
	IntOp $6 $4 - $5                                                       ; so much lower it goes

	; every control goes down
	StrCpy $0 0
	${Do}
		System::Call 'user32::FindWindowEx(p $HWNDPARENT, p r0, p 0, p 0) p.r0'
		${If} $0 = 0
			${Break}
		${EndIf}
		System::Call 'user32::GetWindowRect(p r0, p r9)'
		System::Call 'user32::MapWindowPoints(p 0, p $HWNDPARENT, p r9, i 2)'
		System::Call '*$9(i.r7, i.r8, i, i)'
		IntOp $8 $8 + $6
		System::Call 'user32::SetWindowPos(p r0, p 0, i r7, i r8, i 0, i 0, i 0x15)'
	${Loop}
	System::Call 'user32::GetWindowRect(p $HWNDPARENT, p r9)'
	System::Call '*$9(i.r0, i.r1, i.r7, i.r8)'
	IntOp $7 $7 - $0
	IntOp $8 $8 - $1
	IntOp $8 $8 + $6
	IntOp $5 $6 / 2
	IntOp $1 $1 - $5
	System::Call 'user32::SetWindowPos(p $HWNDPARENT, p 0, i r0, i r1, i r7, i r8, i 0x14)'
	System::Free $9

	; the header of the template goes, also the line below it and the one above the buttons
	!insertmacro Hide 1034
	!insertmacro Hide 1035
	!insertmacro Hide 1036
	!insertmacro Hide 1037
	!insertmacro Hide 1038
	!insertmacro Hide 1039
	!insertmacro Hide 1028
	!insertmacro Hide 1256

	System::Call 'user32::CreateWindowEx(i 0, t "STATIC", t "", i 0x5000000E, i 0, i 0, i r2, i r4, p $HWNDPARENT, p 0, p 0, p 0) p.s'
	Pop $Strip
	; it lies in the file in several sizes: those of this window at 100, 125, 150, 175, 200 and 250 %. The next larger one is taken and made a little smaller by GDI+, which keeps it smooth.
	!insertmacro StripFile 579 "${If} $2 <= 579"
	!insertmacro StripFile 662 "${ElseIf} $2 <= 662"
	!insertmacro StripFile 828 "${ElseIf} $2 <= 828"
	!insertmacro StripFile 993 "${ElseIf} $2 <= 993"
	!insertmacro StripFile 1076 "${ElseIf} $2 <= 1076"
	!insertmacro StripFile 1407 "${Else}"
	${EndIf}
	System::Call '*(i 1, p 0, i 0, i 0) p.R0'
	System::Call 'gdiplus::GdiplusStartup(*p.R1, p R0, p 0)'
	System::Free $R0
	System::Call 'gdiplus::GdipCreateBitmapFromFile(w "$PLUGINSDIR\strip.png", *p.R2)'
	System::Call 'gdiplus::GdipCreateBitmapFromScan0(i r2, i r4, i 0, i 0x22009, p 0, *p.R3)'
	System::Call 'gdiplus::GdipGetImageGraphicsContext(p R3, *p.R4)'
	System::Call 'gdiplus::GdipSetInterpolationMode(p R4, i 7)'
	System::Call 'gdiplus::GdipSetPixelOffsetMode(p R4, i 2)'
	System::Call 'gdiplus::GdipDrawImageRectI(p R4, p R2, i 0, i 0, i r2, i r4)'
	System::Call 'gdiplus::GdipCreateHBITMAPFromBitmap(p R3, *p.R5, i 0xFFFFFFFF)'
	System::Call 'gdiplus::GdipDeleteGraphics(p R4)'
	System::Call 'gdiplus::GdipDisposeImage(p R3)'
	System::Call 'gdiplus::GdipDisposeImage(p R2)'
	System::Call 'gdiplus::GdiplusShutdown(p R1)'
	SendMessage $Strip 0x172 0 $R5

	CreateFont $BigFont "Segoe UI Semibold" 14 600
	SetCtlColors $HWNDPARENT "" FFFFFF
FunctionEnd
!macroend
!macro Hide id
	GetDlgItem $0 $HWNDPARENT ${id}
	ShowWindow $0 ${SW_HIDE}
!macroend
!macro FilesPage UN
Function ${UN}FilesShow
	; one large line and the bar below it, on white
	FindWindow $Dialog "#32770" "" $HWNDPARENT
	SetCtlColors $Dialog "" FFFFFF
	System::Call '*(i 0, i 4, i 300, i 28) p.r9'                           ; the places of both, in the units of the page
	System::Call 'user32::MapDialogRect(p $Dialog, p r9)'
	System::Call '*$9(i, i.r1, i.r2, i.r3)'
	GetDlgItem $0 $Dialog 1006
	SetCtlColors $0 202020 FFFFFF
	SendMessage $0 ${WM_SETFONT} $BigFont 1
	IntOp $4 $3 - $1
	System::Call 'user32::SetWindowPos(p r0, p 0, i 0, i r1, i r2, i r4, i 0x14)'
	GetDlgItem $0 $Dialog 1004
	IntOp $4 $1 * 3
	IntOp $3 $3 + $1
	System::Call 'user32::SetWindowPos(p r0, p 0, i 0, i r3, i r2, i r4, i 0x14)'
	System::Free $9
	GetDlgItem $0 $HWNDPARENT 1
	ShowWindow $0 ${SW_HIDE}
	GetDlgItem $0 $HWNDPARENT 3
	ShowWindow $0 ${SW_HIDE}
FunctionEnd
!macroend
!insertmacro WindowInit ""
!insertmacro WindowInit "un."
!insertmacro FilesPage ""
!insertmacro FilesPage "un."

!macro Buttons main cancel
	GetDlgItem $0 $HWNDPARENT 1
	SendMessage $0 ${WM_SETTEXT} 0 "STR:${main}"
	ShowWindow $0 ${SW_SHOW}
	GetDlgItem $0 $HWNDPARENT 3
	ShowWindow $0 ${SW_HIDE}
	GetDlgItem $0 $HWNDPARENT 2
	!if "${cancel}" == ""
		ShowWindow $0 ${SW_HIDE}
	!else
		SendMessage $0 ${WM_SETTEXT} 0 "STR:${cancel}"
	!endif
!macroend
!macro Page
	nsDialogs::Create 1018
	Pop $Dialog
	SetCtlColors $Dialog "" FFFFFF
!macroend
!macro Big y text
	${NSD_CreateLabel} 0 ${y}u 100% 16u "${text}"
	Pop $0
	SetCtlColors $0 202020 FFFFFF
	SendMessage $0 ${WM_SETFONT} $BigFont 1
!macroend
!macro Text y h text
	${NSD_CreateLabel} 0 ${y}u 100% ${h}u "${text}"
	Pop $Grey
	SetCtlColors $Grey 404040 FFFFFF
!macroend

; ---------------------------------------------------------------------- the list of files, files.txt

; Behind the first space of a text
!macro AfterSpace text
	${Do}
		StrCpy $R9 ${text} 1
		StrCpy ${text} ${text} "" 1
		${If} $R9 == " "
		${OrIf} $R9 == ""
			${Break}
		${EndIf}
	${Loop}
!macroend

; The next file that the game fetches by itself, out of later.txt, which has five lines for each: number of its packed file, size of that, and its own size, checksum and path. In: $R5, the file that was opened. Out: $R0, $R1, $R4, $R7 and $R2, or the error flag at the end.
!macro NextLater
	ClearErrors
	FileRead $R5 $R0
	FileRead $R5 $R1
	FileRead $R5 $R4
	FileRead $R5 $R7
	FileRead $R5 $R2
	StrCpy $R1 $R1 -1
	StrCpy $R4 $R4 -1
	StrCpy $R7 $R7 -1
	StrCpy $R2 $R2 -1
!macroend

; A line that was read, without its end
!macro CutLine text
	${Do}
		StrCpy $R9 ${text} 1 -1
		${If} $R9 != "$\n"
		${AndIf} $R9 != "$\r"
			${Break}
		${EndIf}
		StrCpy ${text} ${text} -1
	${Loop}
!macroend

; The path in a line of a list, with "\" between its folders, or nothing if the line names no file, or one that lies outside the folder of the game. Uses $R0, $R1 and $R9.
!macro PathOfLine line
	StrCpy $R1 ${line} 5
	StrCpy $R0 ${line} 4
	${If} $R1 == "file "
	${OrIf} $R0 == "run "
		!insertmacro AfterSpace ${line}
		!insertmacro AfterSpace ${line}
		!insertmacro AfterSpace ${line}
		!insertmacro AfterSpace ${line}
		!insertmacro CutLine ${line}
		${WordFind} "${line}" ".." "E+1{" $R1                          ; nothing outside the folder of the game
		${IfNot} ${Errors}
			StrCpy ${line} ""
		${EndIf}
		StrCpy $R1 ${line} 1
		StrCpy $R0 ${line} 1 1
		${If} $R1 == "/"
		${OrIf} $R1 == "\"
		${OrIf} $R0 == ":"
			StrCpy ${line} ""
		${EndIf}
		${WordReplace} "${line}" "/" "\" "+" ${line}
	${Else}
		StrCpy ${line} ""
	${EndIf}
!macroend

!macro ListFunctions UN
; Deletes every file of one list that does not stand in another one, and the folders that are empty afterwards. In: the list, and the other list or nothing. The paths are below $INSTDIR.
Function ${UN}DeleteListed
	Pop $R8                                                                ; the other one
	Pop $R7
	StrCpy $R6 0
	${If} $R8 != ""
		ClearErrors
		FileOpen $R5 $R8 r
		${If} ${Errors}
			Return                                                 ; without it nobody knows what may go
		${EndIf}
		FileSeek $R5 0 END $R4
		FileSeek $R5 0 SET
		IntOp $R4 $R4 + 2
		System::Alloc $R4                                              ; it is all zeros, so the text ends
		Pop $R6
		System::Call 'kernel32::ReadFile(p R5, p R6, i R4, *i.R3, p 0) i.R3'
		FileClose $R5
	${EndIf}
	${ForEach} $R3 1 2 + 1                                                 ; first the files, then the folders
		ClearErrors
		FileOpen $R5 $R7 r
		${If} ${Errors}
			${Break}
		${EndIf}
		${Do}
			ClearErrors
			FileRead $R5 $R2
			${If} ${Errors}
				${Break}
			${EndIf}
			!insertmacro PathOfLine $R2
			${If} $R2 == ""
				${Continue}
			${EndIf}
			${If} $R6 P<> 0
				${WordReplace} "$R2" "\" "/" "+" $R1
				StrCpy $R1 " $R1$\n"
				System::Call 'shlwapi::StrStrIA(p R6, m R1) p.R0'
				${If} $R0 P<> 0
					${Continue}
				${EndIf}
			${EndIf}
			${If} $R3 = 1
				Delete "$INSTDIR\$R2"
			${Else}
				${Do}
					${GetParent} "$R2" $R2
					${If} $R2 == ""
						${Break}
					${EndIf}
					RMDir "$INSTDIR\$R2"
				${Loop}
			${EndIf}
		${Loop}
		FileClose $R5
	${Next}
	${If} $R6 P<> 0
		System::Free $R6
	${EndIf}
FunctionEnd

; Does the game in a folder run? It is asked for until it does not. In: the folder. Out: 0, or 1 if the player gave up.
Function ${UN}WaitForGame
	Pop $R2
	StrCpy $R0 0
	${Do}
		${IfNot} ${FileExists} "$R2\${EXE}"
			${Break}
		${EndIf}
		ClearErrors
		FileOpen $R1 "$R2\${EXE}" a
		${IfNot} ${Errors}
			FileClose $R1
			${Break}
		${EndIf}
		MessageBox MB_RETRYCANCEL|MB_ICONINFORMATION "The game is running. Close it first, then press Retry." /SD IDCANCEL IDRETRY +2
		StrCpy $R0 1
	${LoopUntil} $R0 = 1
	Push $R0
FunctionEnd
!macroend

; What the game keeps for its own updates. It is named one by one: where the game lies right on a drive, a folder "update" may belong to somebody else.
!macro DropUpdate
	RMDir /r "$INSTDIR\update\new"
	RMDir /r "$INSTDIR\update\old"
	RMDir /r "$INSTDIR\update\parts"
	!insertmacro DropMarks "$INSTDIR"
	RMDir "$INSTDIR\update"
!macroend
!macro DropMarks folder
	Delete "${folder}\update\ready"
	Delete "${folder}\update\ready.part"
	Delete "${folder}\update\made"
	Delete "${folder}\update\tried"
	Delete "${folder}\update\done"
	Delete "${folder}\update\failed"
	Delete "${folder}\update\check"
	Delete "${folder}\update\join"
	Delete "${folder}\update\try"
	Delete "${folder}\update\try.part"
	Delete "${folder}\update\fetching.lock"
!macroend
!insertmacro ListFunctions ""
!insertmacro ListFunctions "un."

!include "${HERE}/other-game.nsh"

; ---------------------------------------------------------------------- what is here already

; What the program in a folder calls itself, if it is ours and its graphics or its program files lie beside it. In: the folder. Out: its version, or nothing.
Function NameOf
	Pop $R0
	StrCpy $R1 "$R0\${EXE}"
	${IfNot} ${FileExists} $R1
		StrCpy $R1 "$R0\${EXE_BEFORE}"
	${EndIf}
	${If} $R0 == ""
	${OrIfNot} ${FileExists} $R1
	${OrIfNot} ${FileExists} "$R0\baseset\*.*"
		Push ""
		Return
	${EndIf}

	; Half a move by the installer of an earlier version: the game is still whole where it came from.
	ClearErrors
	FileOpen $R2 "$R0\moving-here.txt" r
	${IfNot} ${Errors}
		FileRead $R2 $R3
		FileRead $R2 $R3
		FileClose $R2
		${Do}
			StrCpy $R4 $R3 1 -1
			${If} $R4 != "$\n"
			${AndIf} $R4 != "$\r"
				${Break}
			${EndIf}
			StrCpy $R3 $R3 -1
		${Loop}
		${If} $R3 != ""
		${AndIf} ${FileExists} "$R3\${EXE}"
			Push ""
			Return
		${EndIf}
	${EndIf}

	StrCpy $R0 "3.1 or older"
	System::Call 'version::GetFileVersionInfoSize(t R1, p 0) i.R2'
	${If} $R2 > 0
		System::Alloc $R2
		Pop $R3
		System::Call 'version::GetFileVersionInfo(t R1, i 0, i R2, p R3)'
		; the first language of the file; the program says "together-6.1" there
		System::Call 'version::VerQueryValue(p R3, t "\VarFileInfo\Translation", *p.R5, *i.R6) i.R7'
		${If} $R7 <> 0
			System::Call '*$R5(&i2.R6, &i2.R7)'
			IntFmt $R6 "%04X" $R6
			IntFmt $R7 "%04X" $R7
			System::Call 'version::VerQueryValue(p R3, t "\StringFileInfo\$R6$R7\ProductVersion", *p.R5, *i.R6) i.R7'
			${If} $R7 <> 0
				System::Call '*$R5(&t64.R6)'
				StrCpy $R7 $R6 9
				${If} $R7 == "together-"
					StrCpy $R0 $R6 "" 9
				${EndIf}
			${EndIf}
		${EndIf}
		System::Free $R3
	${EndIf}
	Push $R0
FunctionEnd

; Is a file of this version in a folder already, as it should be? Where a list lies, its checksums decide, otherwise the sizes of the files. In: $R2, $R4 and $R7, its path, size and checksum; the folder, and its list as Load gives it, or 0. Out: 1 or 0.
Function IsThere
	Exch $1
	Exch
	Exch $0
	Push $2
	Push $3
	Push $4
	Push $R9
	!insertmacro Look "$0\$R2"
	StrCpy $0 0
	${If} $Attributes <> -1
	${AndIf} $Bytes == $R4
		StrCpy $0 1
		${If} $1 P<> 0
			StrCpy $0 0
			StrCpy $2 "$\nfile $R4 $R7 "
			StrLen $3 $2
			${Do}                                                  ; two files may be the same
				System::Call 'msvcrt::strstr(p r1, m r2) p.r1 ? c'
				${If} $1 P= 0
					${Break}
				${EndIf}
				IntPtrOp $1 $1 + $3
				System::Call 'shlwapi::StrChrA(p r1, i 10) p.r4'
				IntPtrOp $4 $4 - $1
				IntOp $4 $4 + 1                                ; the zero at the end counts
				System::Call 'kernel32::lstrcpynA(m.s, p r1, i r4)'
				Pop $4
				!insertmacro AfterSpace $4                     ; behind the number of its packed file
				${If} $4 == $R2
					StrCpy $0 1
					${Break}
				${EndIf}
			${Loop}
		${EndIf}
	${EndIf}
	Pop $R9
	Pop $4
	Pop $3
	Pop $2
	Exch $0
	Exch
	Pop $1
FunctionEnd

; What the game fetches by itself once this file has done its work in a folder, and what goes from the disk there because this version does not need it. The setup file brings our own part, so only the rest counts,
; and each packed file once, with its packed size. What lies in the other game is taken over from there. In: the folder. Out: $Fetch and $Gone, in bytes, and $FromOther, how many files come from the other game.
Function CountUpdate
	Exch $0
	Push $1
	Push $2
	StrCpy $Fetch 0
	StrCpy $Gone 0
	StrCpy $FromOther 0
	Push "$0\files.txt"
	Call Load
	Pop $R8
	StrCpy $2 0
	${If} $Other != ""
		Push "$Other\files.txt"
		Call Load
		Pop $2
	${EndIf}
	StrCpy $R6 ""                                                          ; the packed file that was counted last
	ClearErrors
	FileOpen $R5 "$PLUGINSDIR\later.txt" r
	${Do}
		!insertmacro NextLater
		${If} ${Errors}
			${Break}
		${EndIf}
		${If} $R0 == $R6
			${Continue}
		${EndIf}
		Push $0
		Push $R8
		Call IsThere
		Pop $R3
		${If} $R3 = 0
		${AndIf} $Other != ""
			Push $Other
			Push $2
			Call IsThere
			Pop $R3
			IntOp $FromOther $FromOther + $R3
		${EndIf}
		${If} $R3 = 0
			!insertmacro Add $Fetch $R1
			StrCpy $R6 $R0
		${EndIf}
	${Loop}
	FileClose $R5
	${If} $2 P<> 0
		System::Free $2
	${EndIf}

	${If} $R8 P<> 0
		System::Free $R8
		Push "$PLUGINSDIR\new.txt"
		Call Load
		Pop $R8
		FileOpen $R5 "$0\files.txt" r
		${Do}
			ClearErrors
			FileRead $R5 $R2
			${If} ${Errors}
				${Break}
			${EndIf}
			StrCpy $R1 $R2 4
			${If} $R1 == "file"
			${OrIf} $R1 == "run "
				StrCpy $R4 $R2
				!insertmacro AfterSpace $R2
				!insertmacro AfterSpace $R2
				!insertmacro AfterSpace $R2
				!insertmacro AfterSpace $R2
				!insertmacro CutLine $R2
				StrCpy $R1 " $R2$\n"
				System::Call 'msvcrt::strstr(p R8, m R1) p.R0 ? c'     ; fast
				${If} $R0 P= 0                                 ; slow, and sure
					System::Call 'shlwapi::StrStrIA(p R8, m R1) p.R0'
				${EndIf}
				${If} $R0 P= 0
					!insertmacro PathOfLine $R4
					${If} $R4 != ""
						!insertmacro Look "$0\$R4"
						!insertmacro Add $Gone $Bytes
					${EndIf}
				${EndIf}
			${EndIf}
		${Loop}
		FileClose $R5
		System::Free $R8
	${EndIf}
	Pop $2
	Pop $1
	Pop $0
FunctionEnd

!macro LinkFunctions UN
; Where a shortcut leads
Function ${UN}LinkTarget
	Exch $0
	Push $1
	Push $2
	Push $3
	StrCpy $3 ""
	System::Call 'ole32::CoCreateInstance(g "{00021401-0000-0000-C000-000000000046}", p 0, i 1, g "{000214F9-0000-0000-C000-000000000046}", *p.r1) i.r2'
	${If} $2 = 0
		System::Call '$1->0(g "{0000010b-0000-0000-C000-000000000046}", *p.r2)'
		System::Call '$2->5(w r0, i 0)'
		System::Call '$1->3(w.r3, i ${NSIS_MAX_STRLEN}, p 0, i 0)'
		System::Call '$2->2()'
		System::Call '$1->2()'
	${EndIf}
	StrCpy $0 $3
	Pop $3
	Pop $2
	Pop $1
	Exch $0
FunctionEnd
!macroend
!insertmacro LinkFunctions ""
!insertmacro LinkFunctions "un."

; Another folder in which a game may lie. In: the folder.
Function AddFolder
	Exch $0
	Push $1
	${If} $0 != ""
		GetFullPathName $1 $0                                          ; without a slash at its end, and nothing if it is not there
		${If} $1 != ""
			StrCpy $0 $1
		${EndIf}
		${WordFind} "|$Folders" "|$0|" "E+1{" $1                       ; does it stand there already?
		${If} ${Errors}
			Push $0
			Call NameOf
			Pop $1
			${If} $1 != ""
				StrCpy $Folders "$Folders$0|"
				IntOp $Count $Count + 1
			${EndIf}
		${EndIf}
	${EndIf}
	Pop $1
	Pop $0
FunctionEnd
!macro TryFolder path
	Push "${path}"
	Call AddFolder
!macroend

; The folder to which a shortcut leads. In: the shortcut.
Function AddLink
	Exch $0
	${If} ${FileExists} $0
		Push $0
		Call LinkTarget
		Pop $0
		${GetParent} $0 $0
		!insertmacro TryFolder $0
	${EndIf}
	Pop $0
FunctionEnd
!macro TryLink path
	Push "${path}"
	Call AddLink
!macroend

Function TryDrive          ; called for each drive, its letter in $9
	!insertmacro TryFolder "$9"                                            ; the installer of an earlier version let it go right on an empty drive
	!insertmacro TryFolder "$9Games\OpenTTD-Together"
	!insertmacro TryFolder "$9Games\OpenTTD Together"
	!insertmacro TryFolder "$9Games\OpenTTD-PX"
	Push $0
FunctionEnd

; Looks through the folders below one, for a game that somebody has moved by hand. In: the folder, and how deep it goes. After six seconds it gives up.
Function SearchBelow
	Exch $1
	Exch
	Exch $0
	Push $2
	Push $3
	Push $4
	FindFirst $2 $3 "$0\*.*"
	${DoWhile} $3 != ""
		System::Call 'kernel32::GetTickCount() i.r4'
		IntOp $4 $4 - $Clock
		${If} $4 > 6000
			${Break}
		${EndIf}
		${If} $4 > 600
		${AndIf} $Strip == ""
			StrCpy $Strip "shown"
			Banner::show /NOUNLOAD /set 76 "Is the game here already?" "Looking for an earlier version ..."
		${EndIf}
		${If} $3 != "."
		${AndIf} $3 != ".."
		${AndIf} $3 != "$$Recycle.Bin"
		${AndIf} $3 != "System Volume Information"
		${AndIf} $3 != "Program Files"
		${AndIf} $3 != "Program Files (x86)"
		${AndIf} $3 != "ProgramData"
		${AndIf} $3 != "AppData"
		${AndIf} $3 != "Windows"
		${AndIf} $3 != "Windows.old"
		${AndIf} $3 != "WindowsApps"
		${AndIf} $3 != "node_modules"
		${AndIf} ${FileExists} "$0\$3\*.*"
			${If} ${FileExists} "$0\$3\${EXE}"
				!insertmacro TryFolder "$0\$3"
			${ElseIf} $1 > 1
				IntOp $4 $1 - 1
				Push "$0\$3"
				Push $4
				Call SearchBelow
			${EndIf}
		${EndIf}
		FindNext $2 $3
	${Loop}
	FindClose $2
	Pop $4
	Pop $3
	Pop $2
	Pop $0
	Pop $1
FunctionEnd
Function SearchDrive       ; called for each drive, its letter in $9
	Push $0
	Push $9
	StrCpy $0 $9 2
	Push $0
	Push 4
	Call SearchBelow
	Pop $9
	Pop $0
	Push $0
FunctionEnd

; Every game of ours on this computer: where Windows says that it is, where the shortcuts lead, the usual places, what was started here once, and at last a search.
Function FindGames
	Call FindKnown
	${If} $Count = 0
		System::Call 'kernel32::GetTickCount() i.r0'
		StrCpy $Clock $0
		${GetDrives} "HDD" "SearchDrive"
		${If} $Strip != ""
			Banner::destroy
			StrCpy $Strip ""
		${EndIf}
	${EndIf}
FunctionEnd
Function FindKnown         ; the same without the search
	ReadRegStr $0 HKCU "${KEY}" "InstallLocation"
	!insertmacro TryFolder $0
	!insertmacro TryLink "$DESKTOP\OpenTTD Together.lnk"
	!insertmacro TryLink "$DESKTOP\OpenTTD-Together.lnk"
	!insertmacro TryLink "$DESKTOP\OpenTTD PX.lnk"
	!insertmacro TryLink "$SMPROGRAMS\OpenTTD Together.lnk"
	StrCpy $2 "$APPDATA\Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar"
	FindFirst $0 $1 "$2\*openttd*.lnk"
	${DoWhile} $1 != ""
		!insertmacro TryLink "$2\$1"
		FindNext $0 $1
	${Loop}
	FindClose $0
	${GetDrives} "HDD" "TryDrive"
	StrCpy $0 0                                                            ; Windows remembers the names of programs that were started
	${Do}
		ClearErrors
		EnumRegValue $1 HKCU "Software\Classes\Local Settings\Software\Microsoft\Windows\Shell\MuiCache" $0
		${If} ${Errors}
		${OrIf} $0 > 5000
			${Break}
		${EndIf}
		IntOp $0 $0 + 1
		StrCpy $2 $1 "" -37
		${If} $2 == "\openttd-together.exe.FriendlyAppName"
			StrCpy $2 $1 -37
			!insertmacro TryFolder $2
		${EndIf}
	${Loop}
FunctionEnd

; The number of the version that lies in a folder, 0 before 6.2. In: the folder.
Function SerialOf
	Exch $0
	Push $1
	Push $2
	Push $3
	Push $4
	StrCpy $4 0
	ClearErrors
	FileOpen $0 "$0\files.txt" r
	${IfNot} ${Errors}
		${ForEach} $1 1 6 + 1
			FileRead $0 $2
			StrCpy $3 $2 7
			${If} $3 == "serial "
				StrCpy $4 $2 "" 7
				IntOp $4 $4 + 0                                        ; without the end of the line
			${EndIf}
		${Next}
		FileClose $0
	${EndIf}
	StrCpy $0 $4
	Pop $4
	Pop $3
	Pop $2
	Pop $1
	Exch $0
FunctionEnd

; Takes one of the games that were found: how old it is, how many saved games it has, and whether something has to be asked. In: its folder, or nothing.
Function TakeGame
	Pop $Found
	StrCpy $FoundName ""
	StrCpy $FoundSerial 0
	StrCpy $Saves 0
	StrCpy $TownsAsked 0
	${If} $Found == ""
		Return
	${EndIf}
	Push $Found
	Call NameOf
	Pop $FoundName

	Push $Found
	Call SerialOf
	Pop $FoundSerial
	${If} $FoundSerial < ${FIRST_SERIAL}                                   ; what came before 1.0 were previews. They called themselves 1 to 7.0, and in public they are 0.1 to 0.7
		StrCpy $3 $FoundName 2 -2
		${If} $3 == ".0"
			StrCpy $FoundName $FoundName -2
		${EndIf}
		StrCpy $FoundName "The preview 0.$FoundName"
	${Else}
		StrCpy $FoundName "Version $FoundName"
	${EndIf}

	${ForEach} $3 1 2 + 1
		StrCpy $4 "$Found\save"
		${If} $3 = 2
			StrCpy $4 "$Found\save\autosave"
		${EndIf}
		FindFirst $0 $1 "$4\*.sav"
		${DoWhile} $1 != ""
			IntOp $Saves $Saves + 1
			FindNext $0 $1
		${Loop}
		FindClose $0
	${Next}

	StrCpy $Yours "settings"
	${If} $Saves > 0
		StrCpy $Yours "settings and your saved games ($Saves)"
	${EndIf}

	; The towns of new worlds have another pattern since 6.2. It is asked once, and only if the settings still have what an earlier version has set.
	ClearErrors
	FileOpen $0 "$Found\together.txt" r
	StrCpy $1 "0"
	${IfNot} ${Errors}
		FileRead $0 $1
		FileClose $0
		StrCpy $1 $1 "" 17                                             ; behind "OpenTTD Together "
	${EndIf}
	${VersionCompare} "$1" "6.2" $2
	${If} $2 = 2
	${AndIf} $FoundSerial = 0                                              ; 1.0 is newer than 6.2, and the numbers say the opposite
		Push "$Found\openttd.cfg"
		Push ""
		Call TownPattern
		Pop $1
		${If} $1 == "0"
		${OrIf} $1 == "4"
			StrCpy $TownsAsked 1
		${EndIf}
	${EndIf}
FunctionEnd

; Finds the pattern of the towns in the settings, and writes another one if it is given. Only that one sign of the file changes. In: the settings, and the new pattern or nothing. Out: the one that was there, or nothing.
Function TownPattern
	Pop $R1
	Pop $R0
	StrCpy $R8 ""
	StrCpy $R2 0
	ClearErrors
	${If} $R1 == ""
		FileOpen $R3 $R0 r
	${Else}
		FileOpen $R3 $R0 a
		FileSeek $R3 0 SET
	${EndIf}
	${If} ${Errors}
		Push ""
		Return
	${EndIf}
	${Do}
		ClearErrors
		FileRead $R3 $R4
		${If} ${Errors}
			${Break}
		${EndIf}
		StrCpy $R5 $R4 1
		${If} $R5 == "["
			StrCpy $R2 0
			StrCpy $R5 $R4 9
			${If} $R5 == "[economy]"
				StrCpy $R2 1
			${EndIf}
		${ElseIf} $R2 = 1
			StrCpy $R5 $R4 11
			${If} $R5 == "town_layout"
				FileSeek $R3 0 CUR $R6                         ; behind the line
				StrLen $R7 $R4
				IntOp $R6 $R6 - $R7                            ; where it begins
				StrCpy $R7 11
				${Do}                                          ; the first figure behind the sign =
					StrCpy $R5 $R4 1 $R7
					${If} $R5 == ""
						${Break}
					${EndIf}
					${If} $R5 != " "
					${AndIf} $R5 != "="
						${Break}
					${EndIf}
					IntOp $R7 $R7 + 1
				${Loop}
				StrCpy $R8 $R5
				IntOp $R9 $R7 + 1
				StrCpy $R5 $R4 1 $R9
				${If} $R5 != "$\r"
				${AndIf} $R5 != "$\n"
				${AndIf} $R5 != ""
					StrCpy $R8 ""                          ; it is not one figure alone
				${ElseIf} $R1 != ""
					IntOp $R6 $R6 + $R7
					FileSeek $R3 $R6 SET
					FileWrite $R3 $R1
				${EndIf}
				${Break}
			${EndIf}
		${EndIf}
	${Loop}
	FileClose $R3
	Push $R8
FunctionEnd

Function BestDrive         ; the first one with room, that of Windows last. Called for each drive, its letter in $9
	StrCpy $R1 $WINDIR 3
	System::Call 'kernel32::GetDiskFreeSpaceEx(t r9, *l.R2, *l, *l) i.R3'
	${If} $R3 <> 0
		System::Int64Op $R2 / 1048576
		Pop $R2
		${If} $9 == $R1
			${If} $Folder == ""
				StrCpy $Folder "$9Games\OpenTTD-Together"
			${EndIf}
		${ElseIf} $R2 > ${NEEDS_MB}
		${AndIf} $R4 == ""
			StrCpy $R4 "$9"
		${EndIf}
	${EndIf}
	Push $0
FunctionEnd

; A folder was given on the command line. Is there an older game in another one? /OTHER= says which, otherwise it is the first that is found without a search.
Function FindOther
	Push $Folder
	Call OwnFolder
	Call PlainPath
	Pop $Target
	${GetParameters} $1
	ClearErrors
	${GetOptions} $1 "/OTHER=" $0
	${If} ${Errors}
		Call FindKnown
		StrCpy $0 ""
		StrCpy $1 1
		${DoWhile} $1 <= $Count
			${WordFind} "$Folders" "|" "+$1" $3
			Push $3
			Call PlainPath
			Pop $3
			${If} $3 != $Target
				StrCpy $0 $3
				${Break}
			${EndIf}
			IntOp $1 $1 + 1
		${Loop}
		StrCpy $Count 0
		StrCpy $Folders ""
	${EndIf}
	${If} $0 == ""
		Push $Target
		Call ReadNote
	${Else}
		Push $0
		Call SetOther
	${EndIf}
FunctionEnd

Function .onInit
	SetShellVarContext current
	${IfNot} ${RunningX64}
		MessageBox MB_OK|MB_ICONEXCLAMATION "This Windows is not a 64-bit one. The game needs that." /SD IDOK
		Quit
	${EndIf}
	StrCpy $IconState ${BST_CHECKED}
	StrCpy $TownsState ${BST_CHECKED}
	StrCpy $Count 0
	StrCpy $TakeIt 0
	StrCpy $RemoveIt 0
	StrCpy $RemoveState ${BST_UNCHECKED}
	StrCpy $TakeState ${BST_CHECKED}
	StrCpy $OtherSaid ""
	InitPluginsDir
	File "/oname=$PLUGINSDIR\known.txt" "${STAGE}/known.txt"
	File "/oname=$PLUGINSDIR\later.txt" "${STAGE}/later.txt"
	File "/oname=$PLUGINSDIR\new.txt" "${STAGE}/files.txt"
	${GetParameters} $1
	ClearErrors
	${GetOptions} $1 "/NEWSETTINGS" $0
	${IfNot} ${Errors}
		StrCpy $TakeState ${BST_UNCHECKED}
	${EndIf}
	ClearErrors
	${GetOptions} $1 "/REMOVEOTHER" $0
	${IfNot} ${Errors}
		StrCpy $RemoveState ${BST_CHECKED}
	${EndIf}
	${If} $INSTDIR != ""                                                   ; it was given on the command line
		StrCpy $Folder $INSTDIR
		Call FindOther
		Push $INSTDIR
		Call NameOf
		Pop $0
		${If} $0 != ""
			Push $INSTDIR
			Call TakeGame
		${EndIf}
	${Else}
		Call FindGames
		${If} $Count > 0
			${WordFind} "$Folders" "|" "+1{" $0
			Push $0
			Call TakeGame
			StrCpy $Folder $Found
		${Else}
			StrCpy $R4 ""
			${GetDrives} "HDD" "BestDrive"
			${If} $R4 != ""
				StrCpy $Folder "$R4Games\OpenTTD-Together"
			${EndIf}
		${EndIf}
	${EndIf}
	${If} ${Silent}
		${If} $Folder == ""
			SetErrorLevel 2
			Quit
		${EndIf}
		${If} $Found == ""
			Push $Folder
			Call OwnFolder
			Pop $Folder
			Push $Folder                                           ; the game may lie there since the last time
			Call NameOf
			Pop $0
			${If} $0 != ""
				Push $Folder
				Call TakeGame
			${EndIf}
		${EndIf}
		StrCpy $INSTDIR $Folder
		${If} $FoundSerial > ${SERIAL}
			SetErrorLevel 3
			Quit
		${EndIf}
		${If} $Other == ""
			Push $Folder
			Call ReadNote
		${EndIf}
		Push $Folder
		Call AskOther
		${If} $CanTake = 1
		${AndIf} $TakeState = ${BST_CHECKED}
			StrCpy $TakeIt 1
		${EndIf}
		${If} $Other != ""
		${AndIf} $Other != $Target
		${AndIf} $OtherWhole = 0                                       ; it cannot go, and that is said at the end
			StrCpy $CanRemove 1
		${EndIf}
		${If} $CanRemove = 1
		${AndIf} $RemoveState = ${BST_CHECKED}
			StrCpy $RemoveIt 1
			Push $Other
			Call WaitForGame
			Pop $0
			${If} $0 <> 0
				SetErrorLevel 4
				Quit
			${EndIf}
		${EndIf}
		Push $INSTDIR
		Call WaitForGame
		Pop $0
		${If} $0 <> 0
			SetErrorLevel 4
			Quit
		${EndIf}
	${EndIf}
FunctionEnd
Function .onGUIInit
	Call WindowInit
FunctionEnd

; ---------------------------------------------------------------------- a game that is here already

Var Head
Var Path
Var Said
Function UpdatePage
	${If} $Found == ""
		Abort
	${EndIf}
	!insertmacro Page
	!insertmacro Big 4 ""
	StrCpy $Head $0
	${If} $Count > 1                                                       ; which one?
		${NSD_CreateDropList} 0 25u 238u 80u ""
		Pop $Path
		StrCpy $1 1
		${DoWhile} $1 <= $Count
			${WordFind} "$Folders" "|" "+$1" $0
			${NSD_CB_AddString} $Path $0
			IntOp $1 $1 + 1
		${Loop}
		${NSD_CB_SelectString} $Path $Found
		${NSD_OnChange} $Path OtherGame
	${Else}
		!insertmacro Text 26 10 "$Found"
	${EndIf}
	!insertmacro Text 41 28 ""
	StrCpy $Said $Grey
	${NSD_CreateCheckbox} 0 70u 100% 12u "Put an icon on the desktop"
	Pop $Icon
	SetCtlColors $Icon 202020 FFFFFF
	${NSD_SetState} $Icon $IconState
	${NSD_CreateCheckbox} 0 85u 100% 12u "New worlds get towns with streets in 3x3 blocks, the new standard"
	Pop $Towns
	SetCtlColors $Towns 202020 FFFFFF
	${NSD_SetState} $Towns $TownsState
	${NSD_CreateCheckbox} 0 100u 100% 12u ""
	Pop $RemoveBox
	SetCtlColors $RemoveBox 202020 FFFFFF
	${NSD_Check} $RemoveBox
	${NSD_CreateLink} 0 120u 100% 10u "Install into another folder instead"
	Pop $0
	SetCtlColors $0 0A58B0 FFFFFF
	${NSD_OnClick} $0 Elsewhere
	!insertmacro Buttons "Update" "Cancel"
	Call SayGame
	nsDialogs::Show
FunctionEnd

; What the game that is taken fetches, and what goes from the disk. Out: $0, a sentence.
Function SayAmounts
	Push $Found
	Call CountUpdate
	StrCpy $0 "Nothing has to be fetched"
	${If} $Fetch != 0
		!insertmacro Amount $0 $Fetch 2
		StrCpy $0 "The game then fetches $0 by itself"
	${EndIf}
	System::Int64Op $Gone >= 1000000
	Pop $2
	${If} $2 = 1
		!insertmacro Amount $2 $Gone 2
		StrCpy $0 "$0, and $2 go from the disk"
	${EndIf}
	StrCpy $0 "$0."
FunctionEnd

; Says what happens to the game that is taken.
Function SayGame
	; Was the setup ended before it had removed the other game, as the player had wanted?
	Push $Found
	Call ReadNote
	Push $Found
	Call AskOther
	GetDlgItem $1 $HWNDPARENT 1
	${NSD_SetText} $Head "$FoundName is here already"
	ShowWindow $Icon ${SW_SHOW}
	${If} $FoundSerial > ${SERIAL}
		${NSD_SetText} $Said "It is newer than this file, which brings version ${VERSION}. Nothing has to be done."
		SendMessage $1 ${WM_SETTEXT} 0 "STR:Play"
		ShowWindow $Icon ${SW_HIDE}
	${ElseIf} $FoundSerial = ${SERIAL}
		Call SayAmounts
		${NSD_SetText} $Said "Whatever is broken is put right where it is. Your $Yours stay.$\r$\n$0"
		SendMessage $1 ${WM_SETTEXT} 0 "STR:Repair"
	${Else}
		Call SayAmounts
		${NSD_SetText} $Head "Update to version ${VERSION}"
		${NSD_SetText} $Said "$FoundName is updated where it is. Your $Yours stay.$\r$\n$0"
		SendMessage $1 ${WM_SETTEXT} 0 "STR:Update"
	${EndIf}
	${If} $TownsAsked = 1
	${AndIf} $FoundSerial < ${SERIAL}
		ShowWindow $Towns ${SW_SHOW}
	${Else}
		ShowWindow $Towns ${SW_HIDE}
	${EndIf}
	ShowWindow $RemoveBox ${SW_HIDE}                                       ; it goes on, if they still want it
	${If} $CanRemove = 1
	${AndIf} $FoundSerial <= ${SERIAL}
		!insertmacro Amount $0 $OtherGoes 1
		${NSD_SetText} $RemoveBox "Go on with removing the other game ($0)"
		${If} $Refused = 1                                             ; last time it said that the other game stays
			${NSD_Uncheck} $RemoveBox
		${Else}
			${NSD_Check} $RemoveBox
		${EndIf}
		ShowWindow $RemoveBox ${SW_SHOW}
	${EndIf}
FunctionEnd

Function OtherGame
	Pop $0
	${NSD_GetText} $Path $0
	Push $0
	Call TakeGame
	Call SayGame
FunctionEnd

Function Elsewhere
	Pop $0
	${NSD_GetState} $Icon $IconState
	StrCpy $Target ""
	Push $Found
	Call SetOther
	Push ""
	Call TakeGame
	StrCpy $Folder ""
	StrCpy $R4 ""
	${GetDrives} "HDD" "BestDrive"
	${If} $R4 != ""
		StrCpy $Folder "$R4Games\OpenTTD-Together"
	${EndIf}
	${If} ${FileExists} "$Folder\*.*"
		StrCpy $Folder "$Folder-${VERSION}"
	${EndIf}
	SendMessage $HWNDPARENT 0x408 1 0
FunctionEnd

Function UpdateLeave
	${If} $Found == ""
		Return                                                         ; it goes into another folder
	${EndIf}
	${NSD_GetState} $Icon $IconState
	${NSD_GetState} $Towns $TownsState
	StrCpy $INSTDIR $Found
	${If} $FoundSerial > ${SERIAL}
		Call Play
		Quit
	${EndIf}
	StrCpy $RemoveIt 0
	${NSD_GetState} $RemoveBox $0                                          ; this box begins ticked. The one of the next page does not, and the player may still go there
	${If} $CanRemove = 1
	${AndIf} $0 = ${BST_CHECKED}
		StrCpy $RemoveIt 1
	${EndIf}
	StrCpy $R5 $INSTDIR 3
	System::Call 'kernel32::GetDiskFreeSpaceEx(t R5, *l.R2, *l, *l) i.R3'
	System::Int64Op $R2 / 1048576
	Pop $R2
	${If} $R3 <> 0
	${AndIf} $R2 < 700
		MessageBox MB_OK|MB_ICONEXCLAMATION "There is not enough room for the update: drive $R5 has only $R2 MB free, and 700 MB are needed." /SD IDOK
		Abort
	${EndIf}
	Call MayBeWritten
	Pop $0
	${If} $0 = 0
		Abort
	${EndIf}
	Push $INSTDIR
	Call WaitForGame
	Pop $0
	${If} $0 <> 0
		Abort
	${EndIf}
FunctionEnd

; ---------------------------------------------------------------------- where a new game goes

Var FolderBox
Var YoursBytes     ; how much is copied from the other game
Function NewPage
	${If} $Found != ""
		Abort
	${EndIf}
	!insertmacro Page
	!insertmacro Big 4 "Where should the game go?"
	${NSD_CreateText} 0 27u 238u 12u $Folder
	Pop $FolderBox
	${NSD_OnChange} $FolderBox FolderChanged
	${NSD_CreateButton} 244u 26u 56u 14u "Browse ..."
	Pop $0
	${NSD_OnClick} $0 Browse
	!insertmacro Text 46 10 ""
	StrCpy $Room $Grey
	${NSD_CreateCheckbox} 0 68u 100% 12u "Put an icon on the desktop"
	Pop $Icon
	SetCtlColors $Icon 202020 FFFFFF
	${NSD_SetState} $Icon $IconState
	${NSD_CreateCheckbox} 0 82u 100% 12u "Take the settings of my other game along"
	Pop $TakeBox
	SetCtlColors $TakeBox 202020 FFFFFF
	${NSD_SetState} $TakeBox $TakeState
	${NSD_OnClick} $TakeBox FolderChanged
	!insertmacro Amount $0 $OtherGoes 1
	${NSD_CreateCheckbox} 0 96u 100% 12u "Remove the other game afterwards ($0)"
	Pop $RemoveBox
	SetCtlColors $RemoveBox 202020 FFFFFF
	${NSD_SetState} $RemoveBox $RemoveState
	${NSD_OnClick} $RemoveBox FolderChanged
	!insertmacro Text 112 20 ""
	StrCpy $FetchSaid $Grey
	!insertmacro Buttons "Install" "Cancel"
	Push $FolderBox
	Call FolderChanged
	nsDialogs::Show
FunctionEnd

; Does $Folder lie in another one? Then the text about it is said, and the button cannot be pressed.
!macro NotIn place text
	StrCpy $R5 "${place}"
	${If} $R5 != ""
		StrLen $R6 $R5
		StrCpy $R7 $Folder $R6
		StrCpy $R8 $Folder 1 $R6
		${If} $R7 == $R5
			${If} $R8 == ""
			${OrIf} $R8 == "\"
				Push "${text}"
				Return
			${EndIf}
		${EndIf}
	${EndIf}
!macroend
; What is wrong with $Folder. Out: a sentence, or nothing. How much room its drive has is in $R7 and $R8 then.
Function WrongFolder
	StrCpy $R5 $Folder 2 1
	${If} $R5 != ":\"
		Push "That is not a whole path. It begins with a drive, such as D:\Games\OpenTTD-Together"
		Return
	${EndIf}
	StrLen $R5 $Folder
	${If} $R5 > 120
		Push "That path is too long. Choose a shorter one."
		Return
	${EndIf}
	!insertmacro NotIn "$WINDIR" "Windows lets no game write there. Choose another folder."
	!insertmacro NotIn "$PROGRAMFILES32" "Windows lets no game write there. Choose another folder."
	!insertmacro NotIn "$PROGRAMFILES64" "Windows lets no game write there. Choose another folder."
	ReadEnvStr $R4 "ProgramData"
	!insertmacro NotIn "$R4" "Windows lets no game write there. Choose another folder."
	ReadEnvStr $R4 "OneDrive"
	!insertmacro NotIn "$R4" "That folder lies in OneDrive, which would send the whole game to the internet. Choose another one."
	ReadEnvStr $R4 "OneDriveConsumer"
	!insertmacro NotIn "$R4" "That folder lies in OneDrive, which would send the whole game to the internet. Choose another one."
	ReadEnvStr $R4 "OneDriveCommercial"
	!insertmacro NotIn "$R4" "That folder lies in OneDrive, which would send the whole game to the internet. Choose another one."
	StrCpy $R5 $Folder 3
	StrCpy $R6 $Folder 1
	System::Call 'kernel32::GetDiskFreeSpaceEx(t R5, *l.R2, *l, *l) i.R3'
	${If} $R3 = 0
		Push "There is no drive $R6."
		Return
	${EndIf}
	System::Int64Op $R2 / 1048576
	Pop $R3
	System::Int64Op $R2 / 100000000                                        ; tenths of a gigabyte
	Pop $R2
	IntOp $R7 $R2 / 10
	IntOp $R8 $R2 % 10
	${If} $R3 < ${NEEDS_MB}
		Push "The game needs ${NEEDS_GB} GB, and drive $R6 has only $R7.$R8 GB free. Choose another one."
		Return
	${EndIf}
	System::Int64Op $YoursBytes / 1048576
	Pop $R2
	IntOp $R2 $R2 + ${NEEDS_MB}
	${If} $R3 < $R2
		!insertmacro Amount $R2 $YoursBytes 1
		Push "The game needs ${NEEDS_GB} GB, your files of the other game $R2, and drive $R6 has only $R7.$R8 GB free."
		Return
	${EndIf}
	Push ""
FunctionEnd

; What the two boxes about the other game say for $Folder, and how much is copied then
Function AskBoxes
	Push $Folder
	Call AskOther
	StrCpy $TakeIt 0
	StrCpy $RemoveIt 0
	StrCpy $YoursBytes 0
	ShowWindow $TakeBox ${SW_HIDE}
	ShowWindow $RemoveBox ${SW_HIDE}
	${If} $CanTake = 1
		ShowWindow $TakeBox ${SW_SHOW}
		${NSD_GetState} $TakeBox $TakeState
		${If} $TakeState = ${BST_CHECKED}
			StrCpy $TakeIt 1
		${EndIf}
	${EndIf}
	${If} $CanRemove = 1
		ShowWindow $RemoveBox ${SW_SHOW}
		${NSD_GetState} $RemoveBox $RemoveState
		${If} $RemoveState = ${BST_CHECKED}
			StrCpy $RemoveIt 1
			!insertmacro Add $YoursBytes $OtherWorlds
			System::Int64Op $OtherForeign > 1000000000
			Pop $0
			${If} $0 = 0
				!insertmacro Add $YoursBytes $OtherForeign
			${EndIf}
		${EndIf}
	${EndIf}
	${If} $TakeIt = 1
	${OrIf} $RemoveIt = 1
		!insertmacro Add $YoursBytes $OtherSets
	${EndIf}
FunctionEnd

Function FolderChanged
	Pop $0
	${NSD_GetText} $FolderBox $Folder
	GetDlgItem $1 $HWNDPARENT 1
	Call AskBoxes
	StrCpy $Fetch ${FETCH_BYTES}
	StrCpy $FromOther 0
	${If} ${FileExists} "$Folder\content_download\*.*"                     ; some of it may lie there, if it was stopped in the middle
	${OrIf} $Other != ""
		Push $Folder
		Call CountUpdate
	${EndIf}
	!insertmacro Amount $0 $Fetch 2
	${If} $FromOther <> 0
	${AndIf} $Fetch != 0
		${NSD_SetText} $FetchSaid "The graphics are taken from your other game. What is new since then, $0, the game fetches by itself at its first start."
	${ElseIf} $FromOther <> 0
		${NSD_SetText} $FetchSaid "The graphics are taken from your other game."
	${ElseIf} $Fetch != 0
		${NSD_SetText} $FetchSaid "At its first start the game fetches its graphics by itself: $0, once. You can stop and go on whenever you like."
	${Else}
		${NSD_SetText} $FetchSaid ""
	${EndIf}
	Call WrongFolder
	Pop $0
	${If} $0 != ""
		${NSD_SetText} $Room $0
		SetCtlColors $Room B03000 FFFFFF
		EnableWindow $1 0
	${Else}
		${NSD_SetText} $Room "The game needs ${NEEDS_GB} GB. Drive $R6 has $R7 GB free."
		SetCtlColors $Room 404040 FFFFFF
		EnableWindow $1 1
	${EndIf}
	System::Call 'user32::InvalidateRect(p $Room, p 0, i 1)'
FunctionEnd

; Other things lie in a folder: then the game gets one of its own in it. In and out: the folder.
Function OwnFolder
	Exch $0
	Push $1
	Push $2
	Push $0
	Call NameOf
	Pop $1
	${If} $1 == ""
	${AndIfNot} ${FileExists} "$0\remove-the-game.exe"                     ; it was stopped in the middle, or removed with the saved games kept
	${AndIfNot} ${FileExists} "$0\openttd.cfg"
		StrLen $1 $0
		${If} $1 < 4
			StrCpy $2 "a whole drive"
		${Else}
			FindFirst $1 $2 "$0\*.*"
			${Do}
				${If} $2 != "."
				${AndIf} $2 != ".."
					${Break}
				${EndIf}
				FindNext $1 $2
			${Loop}
			FindClose $1
		${EndIf}
		${If} $2 != ""
			StrCpy $1 $0 1 -1
			${If} $1 == "\"
				StrCpy $0 $0 -1
			${EndIf}
			StrCpy $0 "$0\OpenTTD-Together"
		${EndIf}
	${EndIf}
	Pop $2
	Pop $1
	Exch $0
FunctionEnd

Function Browse
	Pop $0
	nsDialogs::SelectFolderDialog "Where should the game go?" "$Folder"
	Pop $0
	${If} $0 != error
		Push $0
		Call OwnFolder
		Pop $0
		${NSD_SetText} $FolderBox $0
	${EndIf}
FunctionEnd

; May files be written into $INSTDIR? Out: 1, or 0 after it was said that they may not.
Function MayBeWritten
	StrCpy $R1 0
	${IfNot} ${FileExists} "$INSTDIR\*.*"
		StrCpy $R1 1
	${EndIf}
	CreateDirectory $INSTDIR
	ClearErrors
	FileOpen $R0 "$INSTDIR\write-test.tmp" w
	${If} ${Errors}
		MessageBox MB_OK|MB_ICONEXCLAMATION "Windows does not let the game write into this folder:$\r$\n$INSTDIR$\r$\n$\r$\nChoose another one, for example in your own folder." /SD IDOK
		Push 0
		Return
	${EndIf}
	FileClose $R0
	Delete "$INSTDIR\write-test.tmp"
	${If} $R1 = 1
		RMDir $INSTDIR
	${EndIf}
	Push 1
FunctionEnd

Function NewLeave
	${NSD_GetState} $Icon $IconState
	${NSD_GetText} $FolderBox $Folder
	${DoWhile} $Folder != ""                                               ; without a slash at its end
		StrCpy $0 $Folder 1 -1
		${If} $0 != "\"
		${AndIf} $0 != " "
			${Break}
		${EndIf}
		StrCpy $Folder $Folder -1
	${Loop}
	Push $Folder
	Call OwnFolder
	Pop $0
	${If} $0 != $Folder
		MessageBox MB_OKCANCEL|MB_ICONINFORMATION "Other things lie in this folder, so the game gets one of its own in it:$\r$\n$0" /SD IDOK IDOK own
		Abort
		own:
		StrCpy $Folder $0
	${EndIf}
	StrCpy $INSTDIR $Folder
	Call AskBoxes
	Call MayBeWritten
	Pop $0
	${If} $0 = 0
		Abort
	${EndIf}
	; It may be a game of ours that was not found.
	Push $INSTDIR
	Call NameOf
	Pop $0
	${If} $0 != ""
		Push $INSTDIR
		Call TakeGame
		StrCpy $TownsAsked 0
		${If} $FoundSerial > ${SERIAL}
			MessageBox MB_OK|MB_ICONINFORMATION "$FoundName is in this folder already. It is newer than this file, which brings version ${VERSION}." /SD IDOK
			Push ""
			Call TakeGame
			Abort
		${EndIf}
	${EndIf}
	Push $INSTDIR
	Call WaitForGame
	Pop $0
	${If} $0 <> 0
		Push ""
		Call TakeGame
		Abort
	${EndIf}
	${If} $RemoveIt = 1
		Push $Other
		Call WaitForGame
		Pop $0
		${If} $0 <> 0
			Push ""
			Call TakeGame
			Abort
		${EndIf}
	${EndIf}
FunctionEnd

; ---------------------------------------------------------------------- laying it down

; The shortcut of an earlier version goes, if it leads to a game of ours. In: the shortcut.
Function DropLink
	Exch $0
	Push $1
	Push $2
	${If} ${FileExists} $0
		Push $0
		Call LinkTarget
		Pop $1
		${GetFileName} $1 $2
		${GetParent} $1 $1
		${If} $2 == "${EXE}"
		${OrIf} $2 == "${EXE_BEFORE}"
			${If} $IconState = ${BST_CHECKED}
			${OrIf} $1 == $INSTDIR
				Delete $0
			${EndIf}
		${EndIf}
	${EndIf}
	Pop $2
	Pop $1
	Pop $0
FunctionEnd

!macro DropIcon path
	Push "${path}"
	Call DropLink
!macroend

Section
	StrLen $0 $INSTDIR
	${If} $0 < 2                                                           ; no folder at all. Right on a drive it is "D:", because NSIS leaves out a slash at the end
		SetErrorLevel 2
		Abort
	${EndIf}
	SetOutPath $INSTDIR
	SetDetailsPrint textonly
	${If} $Found != ""
		DetailPrint "The game is being updated"
	${Else}
		DetailPrint "The game is being installed"
	${EndIf}
	SetDetailsPrint none

	; Until everything lies there, the game knows no list: so it cannot mix two versions if this is stopped in the middle. What the game itself wanted to change waits no longer.
	InitPluginsDir
	Delete "$PLUGINSDIR\before.txt"
	CopyFiles /SILENT "$INSTDIR\files.txt" "$PLUGINSDIR\before.txt"
	Delete "$INSTDIR\files.txt"
	!insertmacro DropUpdate

	WriteUninstaller "$INSTDIR\remove-the-game.exe"                        ; first of all: by this file the next start knows the folder again, when this one is stopped in the middle
	Call WriteNote
	SetOverwrite on
	!include "${STAGE}/together-files.nsh"                                 ; made from the list of files of this version, the program last
	SetOutPath $INSTDIR
	File "${STAGE}/files.txt"
	Call TakeSettings
	SetOverwrite off
	File "${STAGE}/openttd.cfg"                                            ; the settings for the first start; those of the player stay
	SetOverwrite on

	; what only the version before had
	${If} ${FileExists} "$PLUGINSDIR\before.txt"
		Push "$PLUGINSDIR\before.txt"
		Push "$INSTDIR\files.txt"
		Call DeleteListed
	${ElseIf} $Found != ""                                                 ; before 6.2 there was no list, but only languages went, and once the program got another name
		Delete "$INSTDIR\${EXE_BEFORE}"
		Delete "$INSTDIR\lang\*.lng"
		FindFirst $0 $1 "$INSTDIR\lang\*.*"
		${DoWhile} $1 != ""
			${If} $1 != "."
			${AndIf} $1 != ".."
			${AndIf} $1 != "${VERSION}"
			${AndIf} ${FileExists} "$INSTDIR\lang\$1\*.*"
				Delete "$INSTDIR\lang\$1\*.lng"
				RMDir "$INSTDIR\lang\$1"
			${EndIf}
			FindNext $0 $1
		${Loop}
		FindClose $0
	${EndIf}
	${If} $Found != ""                                                     ; the game compares every file at its next start, also those that this setup does not bring
		CreateDirectory "$INSTDIR\update"
		FileOpen $0 "$INSTDIR\update\check" w
		FileClose $0
	${EndIf}
	ClearErrors
	ReadINIStr $0 "$INSTDIR\openttd.cfg" "newgrf-static" "${ALWAYS_ON}"
	${If} ${Errors}                                                        ; settings of an early version do not load the set that is in every game
		WriteINIStr "$INSTDIR\openttd.cfg" "newgrf-static" "${ALWAYS_ON}" ""
	${EndIf}
	${If} $TownsAsked = 1
	${AndIf} $TownsState = ${BST_CHECKED}
		Push "$INSTDIR\openttd.cfg"
		Push "3"
		Call TownPattern
		Pop $0
	${EndIf}
	FileOpen $0 "$INSTDIR\together.txt" w
	FileWrite $0 "OpenTTD Together ${VERSION}$\r$\nQuestions about settings with a new value have been answered up to this version. Without this file the setup asks them again.$\r$\n"
	FileClose $0

	WriteUninstaller "$INSTDIR\remove-the-game.exe"
	!insertmacro DropIcon "$DESKTOP\OpenTTD-Together.lnk"
	!insertmacro DropIcon "$DESKTOP\OpenTTD PX.lnk"
	!insertmacro DropIcon "$DESKTOP\OpenTTD Together.lnk"
	SetOutPath $INSTDIR
	; -X: only the sets of this folder, not what another OpenTTD left in Documents. -c: the settings of this folder, also when somebody deleted them to begin anew
	${If} $IconState = ${BST_CHECKED}
		CreateShortcut "$DESKTOP\OpenTTD Together.lnk" "$INSTDIR\${EXE}" '-X -c "$INSTDIR\openttd.cfg"'
	${EndIf}
	CreateShortcut "$SMPROGRAMS\OpenTTD Together.lnk" "$INSTDIR\${EXE}" '-X -c "$INSTDIR\openttd.cfg"'

	WriteRegStr HKCU "${KEY}" "DisplayName" "${NAME}"
	WriteRegStr HKCU "${KEY}" "DisplayVersion" "${VERSION}"
	WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\${EXE}"
	WriteRegStr HKCU "${KEY}" "Publisher" "The makers of OpenTTD Together"
	StrCpy $1 $INSTDIR
	StrLen $0 $1
	${If} $0 = 2
		StrCpy $1 "$1\"
	${EndIf}
	WriteRegStr HKCU "${KEY}" "InstallLocation" $1
	WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\remove-the-game.exe"'
	WriteRegStr HKCU "${KEY}" "URLInfoAbout" "https://github.com/RKlc/openttd-together"
	WriteRegDWORD HKCU "${KEY}" "EstimatedSize" ${SIZE_KB}
	WriteRegDWORD HKCU "${KEY}" "NoModify" 1
	WriteRegDWORD HKCU "${KEY}" "NoRepair" 1

	Call HandleOther
	${If} $Other != ""
		Push 0
		Call TakeGraphics
		${If} $Found == ""                                             ; what is really left, for the last page
			StrCpy $0 $Other
			StrCpy $1 $FromOther
			StrCpy $Other ""
			Push $INSTDIR
			Call CountUpdate
			StrCpy $Other $0
			StrCpy $FromOther $1
		${EndIf}
	${EndIf}
	${If} ${Silent}
	${AndIf} $RemoveIt = 1                                                 ; it is still there
		SetErrorLevel 5
	${EndIf}
SectionEnd

Function .onInstFailed
	MessageBox MB_OK|MB_ICONEXCLAMATION "The game is not complete. Close everything that uses its folder, and start this file again. Your settings and your saved games are there." /SD IDOK
	Quit
FunctionEnd

Function Play
	SetOutPath $INSTDIR
	Exec '"$INSTDIR\${EXE}" -X -c "$INSTDIR\openttd.cfg"'
FunctionEnd

Function ReadyPage
	!insertmacro Page
	${If} $Found == ""
		!insertmacro Big 4 "The game is ready"
		!insertmacro Amount $0 $Fetch 2
		${If} $FromOther <> 0
		${AndIf} $Fetch != 0
			!insertmacro Text 26 20 "It has the graphics of your other game. What is new since then, $0, it fetches by itself at its first start."
		${ElseIf} $Fetch != 0
			!insertmacro Text 26 20 "At its first start it fetches its graphics by itself: $0, once. With a fast connection this takes a few minutes."
		${EndIf}
	${ElseIf} $FoundSerial = ${SERIAL}
		!insertmacro Big 4 "The game is whole again"
		!insertmacro Text 26 20 "At its next start it also looks at its graphics. Your $Yours are there as before."
	${Else}
		!insertmacro Big 4 "The game is updated"
		!insertmacro Text 26 20 "It is version ${VERSION} now. Your $Yours are there as before."
	${EndIf}
	!insertmacro Text 52 20 "When there is a new version, the main menu says so. If something is broken, start this file again: it puts everything right."
	!insertmacro Text 78 30 $OtherSaid
	!insertmacro Buttons "Play" "Close"
	GetDlgItem $0 $HWNDPARENT 2
	EnableWindow $0 1
	nsDialogs::Show
FunctionEnd
Function ReadyLeave
	Call Play
FunctionEnd

; ---------------------------------------------------------------------- removing it

Function un.onInit
	SetShellVarContext current
	${IfNot} ${FileExists} "$INSTDIR\files.txt"
	${AndIfNot} ${FileExists} "$INSTDIR\${EXE}"
		MessageBox MB_OK|MB_ICONEXCLAMATION "There is no game in this folder:$\r$\n$INSTDIR" /SD IDOK
		Quit
	${EndIf}
	StrCpy $KeepSaves ${BST_CHECKED}
	StrCpy $Saves 0
	${ForEach} $3 1 2 + 1
		StrCpy $4 "$INSTDIR\save"
		${If} $3 = 2
			StrCpy $4 "$INSTDIR\save\autosave"
		${EndIf}
		FindFirst $0 $1 "$4\*.sav"
		${DoWhile} $1 != ""
			IntOp $Saves $Saves + 1
			FindNext $0 $1
		${Loop}
		FindClose $0
	${Next}
	${If} ${Silent}
		Push $INSTDIR
		Call un.WaitForGame
		Pop $0
		${If} $0 <> 0
			SetErrorLevel 4
			Quit
		${EndIf}
	${EndIf}
FunctionEnd
Function un.onGUIInit
	Call un.WindowInit
FunctionEnd
Function un.RemovePage
	!insertmacro Page
	!insertmacro Big 4 "Remove OpenTTD Together?"
	!insertmacro Text 26 10 "$INSTDIR"
	!insertmacro Text 42 10 "The game and its graphics go, ${SIZE_GB} GB."
	StrCpy $0 "Keep my settings"
	${If} $Saves > 0
		StrCpy $0 "Keep my settings and my saved games ($Saves)"
	${EndIf}
	${NSD_CreateCheckbox} 0 64u 100% 12u $0
	Pop $Icon
	SetCtlColors $Icon 202020 FFFFFF
	${NSD_Check} $Icon
	!insertmacro Buttons "Remove" "Cancel"
	nsDialogs::Show
FunctionEnd
Function un.RemoveLeave
	${NSD_GetState} $Icon $KeepSaves
	Push $INSTDIR
	Call un.WaitForGame
	Pop $0
	${If} $0 <> 0
		Abort
	${EndIf}
FunctionEnd
; The icon on the desktop goes, if it leads to this game. In: the shortcut.
Function un.DropOwnLink
	Exch $0
	Push $1
	${If} ${FileExists} $0
		Push $0
		Call un.LinkTarget
		Pop $1
		${GetParent} $1 $1
		${If} $1 == $INSTDIR
			Delete $0
		${EndIf}
	${EndIf}
	Pop $1
	Pop $0
FunctionEnd
Section Uninstall
	SetAutoClose true
	SetDetailsPrint textonly
	DetailPrint "The game is being removed"
	SetDetailsPrint none
	Push "$INSTDIR\files.txt"
	Push ""
	Call un.DeleteListed
	!insertmacro DropUpdate
	RMDir "$INSTDIR\baseset"
	Delete "$INSTDIR\files.txt"
	Delete "$INSTDIR\running.lock"
	Delete "$INSTDIR\picture-places.dat"   ; where the pictures of the graphics sets lie: the game writes it anew whenever it is not there
	Delete "$INSTDIR\remove-the-game.exe"
	Delete "$INSTDIR\${NOTE}"
	Delete "$INSTDIR\${HALF}"
	Delete "$SMPROGRAMS\OpenTTD Together.lnk"
	Push "$DESKTOP\OpenTTD Together.lnk"
	Call un.DropOwnLink
	${If} $KeepSaves <> ${BST_CHECKED}
		RMDir /r "$INSTDIR\content_download"   ; what the player fetched from inside the game: saved games need it
		RMDir /r "$INSTDIR\save"
		RMDir /r "$INSTDIR\scenario"
		RMDir /r "$INSTDIR\screenshot"
		RMDir /r "$INSTDIR\recording"
		Delete "$INSTDIR\openttd.cfg"
		Delete "$INSTDIR\private.cfg"
		Delete "$INSTDIR\secrets.cfg"
		Delete "$INSTDIR\favs.cfg"
		Delete "$INSTDIR\hotkeys.cfg"
		Delete "$INSTDIR\windows.cfg"
		Delete "$INSTDIR\session*.log"
		Delete "$INSTDIR\hs.dat"
		Delete "$INSTDIR\together.txt"
		Delete "$INSTDIR\crash-20*.*"
	${EndIf}
	SetOutPath $TEMP                       ; nobody may stand in a folder that goes
	RMDir "$INSTDIR"                       ; only if nothing is left in it
	ReadRegStr $0 HKCU "${KEY}" "InstallLocation"
	${If} $0 == $INSTDIR
		DeleteRegKey HKCU "${KEY}"
	${EndIf}
SectionEnd
Function un.GonePage
	!insertmacro Page
	!insertmacro Big 4 "The game is removed"
	${If} ${FileExists} "$INSTDIR\*.*"
		!insertmacro Text 26 20 "Your saved games and settings lie in $INSTDIR"
	${EndIf}
	!insertmacro Buttons "Close" ""
	nsDialogs::Show
FunctionEnd
