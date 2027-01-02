; An older game that lies in another folder than the one that is installed: its settings are taken along, and nothing changes there.
; $PLUGINSDIR\known.txt has every file of every version so far, files.txt in the other folder those of its own.

!define HALF "taking-along.tmp"         ; a file that is being copied. It gets its name when it is whole

Var Other          ; its folder, or nothing
Var OtherSerial    ; the number of its version, 0 before 6.2
Var OtherWhole     ; 1 if everything in it could be read
Var OtherGoes      ; what goes when it is removed, in bytes
Var OtherSets      ; what the player has put there and what the settings may name: sets, scripts, blueprints, lists of orders. In bytes
Var OtherWorlds    ; saved games, recordings, pictures and the like, in bytes
Var OtherForeign   ; what has nothing to do with the game, in bytes
Var OtherCount     ; how many files of the player were written down
Var Target         ; the folder that is installed into
Var TakeBox
Var TakeState
Var TakeIt         ; 1 if the settings are taken along
Var OtherSaid      ; what was done about it, for the last page
Var CanTake
Var Kind           ; of the folder that is being read: S sets and the like, W worlds and the like, F foreign
Var Named
Var NamedFile
Var GoingFile
Var YoursFile
Var Attributes
Var Bytes
Var Size

; What is there under a path? $Attributes is -1 for nothing. $Bytes is its size.
!macro Look path
	Push "${path}"
	Call Look
!macroend
Function Look
	Exch $0
	Push $1
	Push $2
	Push $3
	System::Call '*(i, i, i, i, i, i, i, i, i) p.r1'
	System::Call 'kernel32::GetFileAttributesExW(w r0, i 0, p r1) i.r2'
	StrCpy $Attributes -1
	StrCpy $Bytes 0
	${If} $2 <> 0
		System::Call '*$1(i.r2, i, i, i, i, i, i, i.r3, i.r0)'
		StrCpy $Attributes $2
		System::Free $1
		System::Call '*(i r0, i r3) p.r1'
		System::Call '*$1(l.r0)'
		StrCpy $Bytes $0
	${EndIf}
	System::Free $1
	Pop $3
	Pop $2
	Pop $1
	Pop $0
FunctionEnd

!macro Add sum bytes
	System::Int64Op ${sum} + ${bytes}
	Pop ${sum}
!macroend

; An amount as the game writes it: 4.37 GB, 830 MB. In: the bytes, and how many figures a gigabyte has behind the point.
!macro Amount out bytes figures
	Push "${bytes}"
	Push "${figures}"
	Call Amount
	Pop ${out}
!macroend
Function Amount
	Exch $1
	Exch
	Exch $0
	Push $2
	Push $3
	System::Int64Op $0 / 1000000
	Pop $2
	${If} $2 >= 1000
		StrCpy $3 100
		${If} $1 = 2
			StrCpy $3 10
		${EndIf}
		IntOp $0 $3 / 2
		IntOp $2 $2 + $0
		IntOp $2 $2 / $3                                               ; tenths or hundredths of a gigabyte
		IntOp $3 1000 / $3
		IntOp $0 $2 / $3
		IntOp $2 $2 % $3
		${If} $1 = 2
			IntFmt $2 "%02d" $2
		${EndIf}
		StrCpy $0 "$0.$2 GB"
	${Else}
		${If} $2 < 1
			StrCpy $2 1
		${EndIf}
		StrCpy $0 "$2 MB"
	${EndIf}
	Pop $3
	Pop $2
	Exch $0
	Exch
	Pop $1
FunctionEnd

; A whole file in the memory, with zeros behind it. In: the file. Out: where it is, or 0. $Size is its size.
Function Load
	Exch $0
	Push $1
	Push $2
	Push $3
	StrCpy $Size 0
	ClearErrors
	FileOpen $1 $0 r
	StrCpy $0 0
	${IfNot} ${Errors}
		FileSeek $1 0 END $Size
		FileSeek $1 0 SET
		IntOp $2 $Size + 4
		System::Alloc $2
		Pop $0
		StrCpy $2 $Size
		System::Call 'kernel32::ReadFile(p r1, p r0, i r2, *i.r3, p 0) i.r2'
		FileClose $1
		${If} $3 <> $Size
			System::Free $0
			StrCpy $0 0
		${EndIf}
	${EndIf}
	Pop $3
	Pop $2
	Pop $1
	Exch $0
FunctionEnd

; ---------------------------------------------------------------------- what lies there

; A file that a list names: it goes into named.txt, and into going.txt if it lies in $Other with the size that the list says. In: $R2 is its path, $R4 its size.
Function NameFile
	FileWriteUTF16LE $NamedFile "$R2$\n"
	!insertmacro Look "$Other\$R2"
	${If} $Attributes <> -1
	${AndIf} $Bytes == $R4
		IntOp $R1 $Attributes & 0x410                                  ; no folder, and nothing that leads elsewhere
		${If} $Named P<> 0
			StrCpy $R0 "$\n$R2$\n"
			System::Call 'msvcrt::wcsstr(p $Named, w R0) p.R0 ? c'
			${If} $R0 P<> 0
				StrCpy $R1 1
			${EndIf}
		${EndIf}
		${If} $R1 = 0
			FileWriteUTF16LE $GoingFile "$R2$\n"
			!insertmacro Add $OtherGoes $Bytes
		${EndIf}
	${EndIf}
FunctionEnd

; Reads known.txt, in which each line has the size of a file and its path. make-setup.py has looked at it.
Function ReadKnown
	FileOpen $R5 "$PLUGINSDIR\known.txt" r
	${Do}
		ClearErrors
		FileRead $R5 $R2
		${If} ${Errors}
			${Break}
		${EndIf}
		StrCpy $R2 $R2 -1
		StrCpy $R4 0
		${Do}
			IntOp $R4 $R4 + 1
			StrCpy $R1 $R2 1 $R4
		${LoopUntil} $R1 == " "
		IntOp $R1 $R4 + 1
		StrCpy $R4 $R2 $R4
		StrCpy $R2 $R2 "" $R1
		Call NameFile
	${Loop}
	FileClose $R5
FunctionEnd

; Reads the list that lies in $Other.
Function ReadList
	ClearErrors
	FileOpen $R5 "$Other\files.txt" r
	${If} ${Errors}
		Return
	${EndIf}
	${Do}
		ClearErrors
		FileRead $R5 $R2
		${If} ${Errors}
			${Break}
		${EndIf}
		StrCpy $R4 $R2
		!insertmacro PathOfLine $R2
		${If} $R2 == ""
			${Continue}
		${EndIf}
		StrCpy $R1 $R2 "" -4                                           ; what belongs to the player is in no list of ours, whatever this one says
		${If} $R1 == ".cfg"
			${Continue}
		${EndIf}
		${WordFind} "$R2" "\" "+1" $R1
		${If} $R1 == "save"
		${OrIf} $R1 == "scenario"
		${OrIf} $R1 == "screenshot"
		${OrIf} $R1 == "recording"
		${OrIf} $R1 == "blueprint"
		${OrIf} $R1 == "crash"
		${OrIf} $R1 == "update"
			${Continue}
		${EndIf}
		${WordFind} "$R4" " " "+2" $R4                                 ; its size
		Call NameFile
	${Loop}
	FileClose $R5
FunctionEnd

; Does a folder lead to another place on the disk? In: the folder. Out: 1 or 0.
Function LeadsElsewhere
	Exch $0
	Push $1
	Push $2
	System::Alloc 700
	Pop $1
	System::Call 'kernel32::FindFirstFileW(w r0, p r1) p.r2'
	StrCpy $0 0
	${If} $2 P<> -1
		System::Call 'kernel32::FindClose(p r2)'
		System::Call '*$1(i.r0, i, i, i, i, i, i, i, i, i.r2)'
		IntOp $0 $0 & 0x400
		${If} $0 <> 0
			StrCpy $0 1
			IntOp $2 $2 & 0xA0000000
			${If} $2 = 0x80000000                                  ; its own content, kept in another way, such as by OneDrive. A junction and a symbolic link have one sign more
				StrCpy $0 0
			${EndIf}
		${EndIf}
	${EndIf}
	System::Free $1
	Pop $2
	Pop $1
	Exch $0
FunctionEnd

; What is a thing right in the folder of the game? In: its name. Out: S, W or F as in $Kind, or nothing for what the game and the setup write for themselves, and for the settings, which are taken by TakeSettings.
Function KindOf
	Exch $0
	Push $1
	StrCpy $1 "|$0|"
	${If} $0 == "save"
	${OrIf} $0 == "scenario"
	${OrIf} $0 == "screenshot"
		StrCpy $0 "W"
	${Else}
		${WordFind} "|files.txt|together.txt|running.lock|remove-the-game.exe|moving-here.txt|write-test.tmp|hwaccel.dat|update|openttd.cfg|openttd.cfg.new|private.cfg|secrets.cfg|favs.cfg|hotkeys.cfg|windows.cfg|${HALF}|" $1 "E+1{" $0
		${IfNot} ${Errors}
			StrCpy $0 ""
		${Else}
			${WordFind} "|baseset|newgrf|content_download|ai|game|data|gm|lang|docs|scripts|social_integration|blueprint|orderlist|hs.dat|" $1 "E+1{" $0
			${IfNot} ${Errors}
				StrCpy $0 "S"
			${Else}
				StrCpy $0 "F"
				StrCpy $1 $1 8
				${If} $1 == "|recordi"
				${OrIf} $1 == "|session"
				${OrIf} $1 == "|crash-2"
				${OrIf} $1 == "|crash|"
					StrCpy $0 "W"
				${EndIf}
			${EndIf}
		${EndIf}
	${EndIf}
	Pop $1
	Exch $0
FunctionEnd

; Writes down every file below a folder that no list names. In: the folder below $Other, with "\" at its end, or nothing for $Other itself.
Function WalkOther
	Exch $0
	Push $1
	Push $2
	Push $3
	Push $4
	ClearErrors
	FindFirst $1 $2 "$Other\$0*.*"
	${If} ${Errors}
		StrCpy $OtherWhole 0
	${EndIf}
	${DoWhile} $2 != ""
		StrCpy $3 "$0$2"
		${If} $2 == "."
		${OrIf} $2 == ".."
			StrCpy $3 ""
		${ElseIf} $0 == ""
			Push $2
			Call KindOf
			Pop $Kind
			${If} $Kind == ""
				StrCpy $3 ""
			${ElseIf} $Kind == "F"
				StrLen $4 $Other                                ; right on a drive, what the game does not know belongs to somebody else
				${If} $4 < 4
					StrCpy $3 ""
				${EndIf}
			${EndIf}
		${EndIf}
		${If} $Kind == "F"                                             ; more than a gigabyte of other things: they stay where they are
			System::Int64Op $OtherForeign > 1000000000
			Pop $4
			${If} $4 = 1
				StrCpy $3 ""
			${EndIf}
		${EndIf}
		${If} $3 != ""
			!insertmacro Look "$Other\$3"
			IntOp $4 $Attributes & 0x10
			${If} $Attributes = -1
				StrCpy $OtherWhole 0
			${ElseIf} $4 <> 0
				Push "$Other\$3"
				Call LeadsElsewhere
				Pop $4
				${If} $4 = 1
					${If} $Kind != "F"
						StrCpy $OtherWhole 0
					${EndIf}
				${ElseIf} "$Other\$3" != $Target
				${AndIfNot} ${FileExists} "$Other\$3\${EXE}"   ; another game of ours
					Push "$3\"
					Call WalkOther
				${EndIf}
			${Else}
				StrCpy $4 "$\n$3$\n"
				System::Call 'shlwapi::StrStrIW(p $Named, w r4) p.r4'
				${If} $4 P= 0
					FileWriteUTF16LE $YoursFile "$Kind$3$\n"
					IntOp $OtherCount $OtherCount + 1
					${If} $Kind == "S"
						!insertmacro Add $OtherSets $Bytes
					${ElseIf} $Kind == "W"
						!insertmacro Add $OtherWorlds $Bytes
					${Else}
						!insertmacro Add $OtherForeign $Bytes
					${EndIf}
				${EndIf}
			${EndIf}
		${EndIf}
		ClearErrors
		FindNext $1 $2
		${If} ${Errors}
			${Break}
		${EndIf}
	${Loop}
	FindClose $1
	Pop $4
	Pop $3
	Pop $2
	Pop $1
	Pop $0
FunctionEnd

; Looks through $Other: going.txt gets the files that go when it is removed, yours.txt those of the player, and the amounts are added up.
Function ReadOther
	Push $0
	Push $1
	StrCpy $OtherWhole 1
	StrCpy $OtherGoes 0
	StrCpy $OtherSets 0
	StrCpy $OtherWorlds 0
	StrCpy $OtherForeign 0
	StrCpy $OtherCount 0
	StrCpy $Kind ""
	ClearErrors
	FileOpen $NamedFile "$PLUGINSDIR\named.txt" w
	FileOpen $GoingFile "$PLUGINSDIR\going.txt" w
	FileWriteUTF16LE $NamedFile "$\n"
	FileWriteUTF16LE $GoingFile "$\n"
	StrCpy $Named 0
	Call ReadList
	FileClose $GoingFile
	Push "$PLUGINSDIR\going.txt"                                           ; what its own list names already is not written down twice
	Call Load
	Pop $Named
	FileOpen $GoingFile "$PLUGINSDIR\going.txt" a
	FileSeek $GoingFile 0 END
	Call ReadKnown
	FileClose $NamedFile
	FileClose $GoingFile
	System::Free $Named
	Push "$PLUGINSDIR\named.txt"
	Call Load
	Pop $Named
	${If} $Named P= 0
		StrCpy $OtherWhole 0
	${Else}
		FileOpen $YoursFile "$PLUGINSDIR\yours.txt" w
		Push ""
		Call WalkOther
		FileClose $YoursFile
		System::Free $Named
	${EndIf}
	Pop $1
	Pop $0
FunctionEnd

; ---------------------------------------------------------------------- what is taken along

; Are two files the same? In: both. Out: 1 or 0.
Function SameFiles
	Exch $1
	Exch
	Exch $0
	Push $2
	Push $3
	Push $4
	Push $5
	Push $6
	Push $7
	!insertmacro Look $0
	StrCpy $2 "$Attributes $Bytes"
	StrCpy $3 $Bytes
	!insertmacro Look $1
	IntOp $4 $Attributes & 0x10
	${If} $2 == "-1 0"
	${OrIf} $Attributes = -1
	${OrIf} $4 <> 0
	${OrIf} $3 != $Bytes
		StrCpy $0 0
	${Else}
		ClearErrors
		FileOpen $2 $0 r
		FileOpen $3 $1 r
		StrCpy $0 0
		${IfNot} ${Errors}
			System::Alloc 2097152
			Pop $4
			IntPtrOp $5 $4 + 1048576
			${Do}
				System::Call 'kernel32::ReadFile(p r2, p r4, i 1048576, *i.r6, p 0) i.r0'
				System::Call 'kernel32::ReadFile(p r3, p r5, i 1048576, *i.r7, p 0) i.r1'
				${If} $0 = 0
				${OrIf} $1 = 0
				${OrIf} $6 <> $7
					StrCpy $0 0
					${Break}
				${EndIf}
				StrCpy $0 1
				${If} $6 = 0
					${Break}
				${EndIf}
				System::Call 'ntdll::RtlCompareMemory(p r4, p r5, p r6) p.r1'
				${If} $1 <> $6
					StrCpy $0 0
					${Break}
				${EndIf}
			${Loop}
			System::Free $4
		${EndIf}
		FileClose $2
		FileClose $3
	${EndIf}
	Pop $7
	Pop $6
	Pop $5
	Pop $4
	Pop $3
	Pop $2
	Exch $0
	Exch
	Pop $1
FunctionEnd

; Copies a file of the other game into this one and compares it there. A file of this game stays: the one that is taken along gets a number behind its name then. In: its path, and the one that it gets. Out: 1, or 0 if it did not work.
Function TakeFile
	Exch $1
	Exch
	Exch $0
	Push $2
	Push $3
	Push $4
	${GetParent} "$INSTDIR\$1" $2
	CreateDirectory $2
	StrCpy $2 $1
	StrCpy $3 1
	${Do}
		${IfNot} ${FileExists} "$INSTDIR\$2"
			StrCpy $4 "$Other\$0"
			StrCpy $2 "$INSTDIR\$2"
			StrCpy $3 "$INSTDIR\${HALF}"
			System::Call 'kernel32::CopyFileW(w r4, w r3, i 0) i.r1'
			${If} $1 <> 0
				Push $4
				Push $3
				Call SameFiles
				Pop $1
			${EndIf}
			${If} $1 <> 0
				System::Call 'kernel32::MoveFileExW(w r3, w r2, i 0) i.r1'
			${EndIf}
			${If} $1 = 0
				Delete $3
			${EndIf}
			${Break}
		${EndIf}
		Push "$Other\$0"
		Push "$INSTDIR\$2"
		Call SameFiles
		Pop $4
		${If} $4 = 1                                                   ; it was taken along before
			StrCpy $1 1
			${Break}
		${EndIf}
		IntOp $3 $3 + 1
		${If} $3 > 99
			StrCpy $1 0
			${Break}
		${EndIf}
		${GetFileExt} $1 $4
		${If} $4 == ""
			StrCpy $2 "$1 ($3)"
		${Else}
			StrLen $2 $4
			IntOp $2 $2 + 1
			StrCpy $2 $1 -$2
			StrCpy $2 "$2 ($3).$4"
		${EndIf}
	${Loop}
	StrCpy $0 $1
	Pop $4
	Pop $3
	Pop $2
	Exch $0
	Exch
	Pop $1
FunctionEnd

; A path in the settings that leads into the other game leads to the same place in this one. Nothing else in the file changes. In: the folder of the other game and that of this one, with a slash at the end.
Function LeadHere
	Exch $1
	Exch
	Exch $0
	Push $2
	Push $3
	Push $4
	Push $5
	Push $6
	Push $7
	Push $8
	Push $9
	Push "$INSTDIR\openttd.cfg"
	Call Load
	Pop $2
	StrCpy $3 0
	${If} $2 P<> 0
		StrCpy $4 $Size
		System::Call 'kernel32::MultiByteToWideChar(i 65001, i 8, p r2, i r4, p 0, i 0) i.r5'
		${If} $5 <> 0                                                  ; otherwise it is not what the game writes, and stays as it is
			IntOp $6 $5 * 2
			IntOp $6 $6 + 4
			System::Alloc $6
			Pop $3
			System::Call 'kernel32::MultiByteToWideChar(i 65001, i 8, p r2, i r4, p r3, i r5) i.r5'
		${EndIf}
		System::Free $2
	${EndIf}
	${If} $3 P<> 0
		System::Call 'shlwapi::StrStrIW(p r3, w r0) p.r6'
		${If} $6 P<> 0
			IntOp $4 $5 * 3
			System::Alloc $4
			Pop $2
			StrCpy $7 $3
			ClearErrors
			FileOpen $8 "$INSTDIR\${HALF}" w
			${Do}
				${If} $6 P= 0
					IntPtrOp $9 $5 * 2
					IntPtrOp $9 $9 + $3
					IntPtrOp $9 $9 - $7                     ; the rest
				${Else}
					IntPtrOp $9 $6 - $7
				${EndIf}
				IntOp $9 $9 / 2
				${If} $9 > 0
					System::Call 'kernel32::WideCharToMultiByte(i 65001, i 0, p r7, i r9, p r2, i r4, p 0, p 0) i.r9'
					System::Call 'kernel32::WriteFile(p r8, p r2, i r9, *i, p 0) i.r9'
					${If} $9 = 0
						SetErrors
					${EndIf}
				${EndIf}
				${If} $6 P= 0
					${Break}
				${EndIf}
				System::Call 'kernel32::WideCharToMultiByte(i 65001, i 0, w r1, i -1, p r2, i r4, p 0, p 0) i.r9'
				IntOp $9 $9 - 1
				System::Call 'kernel32::WriteFile(p r8, p r2, i r9, *i, p 0) i.r9'
				StrLen $9 $0
				IntOp $9 $9 * 2
				IntPtrOp $7 $6 + $9
				System::Call 'shlwapi::StrStrIW(p r7, w r0) p.r6'
			${Loop}
			FileClose $8
			System::Free $2
			StrCpy $7 "$INSTDIR\${HALF}"
			StrCpy $8 "$INSTDIR\openttd.cfg"
			${IfNot} ${Errors}
				System::Call 'kernel32::MoveFileExW(w r7, w r8, i 1) i.r9'
			${EndIf}
			Delete $7
		${EndIf}
		System::Free $3
	${EndIf}
	Pop $9
	Pop $8
	Pop $7
	Pop $6
	Pop $5
	Pop $4
	Pop $3
	Pop $2
	Pop $0
	Pop $1
FunctionEnd

!macro TakeSetting name
	${If} $1 = 1
	${AndIf} ${FileExists} "$Other\${name}"
	${AndIfNot} ${FileExists} "$INSTDIR\${name}"
		Push "${name}"
		Push "${name}"
		Call TakeFile
		Pop $1
	${EndIf}
!macroend
; The settings of the other game become those of this one, if this one has none yet. openttd.cfg comes last: if that one is here, all of them are.
Function TakeSettings
	Push $0
	Push $1
	${If} ${FileExists} "$INSTDIR\openttd.cfg"
		StrCpy $TakeIt 0
	${EndIf}
	${If} $TakeIt = 1
		StrCpy $1 1
		!insertmacro TakeSetting "private.cfg"                         ; the name of the player, the last servers
		!insertmacro TakeSetting "secrets.cfg"                         ; passwords of servers, and the key by which a server knows the player again
		!insertmacro TakeSetting "favs.cfg"
		!insertmacro TakeSetting "hotkeys.cfg"
		!insertmacro TakeSetting "windows.cfg"
		!insertmacro TakeSetting "openttd.cfg"
		${If} $1 = 1
			StrCpy $0 "$INSTDIR\openttd.cfg"
			System::Call 'kernel32::SetFileAttributesW(w r0, i 0x80)' ; the game has to write into it
			Push "$Other\"
			Push "$INSTDIR\"
			Call LeadHere
			${WordReplace} "$Other/" "\" "/" "+" $0
			${WordReplace} "$INSTDIR/" "\" "/" "+" $1
			Push $0
			Push $1
			Call LeadHere
		${Else}
			StrCpy $TakeIt 2                                       ; it did not work
		${EndIf}
	${EndIf}
	Pop $1
	Pop $0
FunctionEnd

; Takes along what the player has put into the other game: what the settings may name. Out: nothing, or the file that could not be taken.
Function TakeFiles
	Push $0
	Push $1
	Push $2
	Push $3
	StrCpy $3 ""
	ClearErrors
	FileOpen $0 "$PLUGINSDIR\yours.txt" r
	${IfNot} ${Errors}
		${Do}
			ClearErrors
			FileReadUTF16LE $0 $1
			${If} ${Errors}
				${Break}
			${EndIf}
			IntOp $OtherCount $OtherCount - 1
			!insertmacro CutLine $1
			StrCpy $Kind $1 1
			StrCpy $1 $1 "" 1
			${If} $Kind == "S"
				Push $1
				Push $1
				Call TakeFile
				Pop $Kind
				${If} $Kind = 0
					StrCpy $3 $1
					${Break}
				${EndIf}
			${EndIf}
		${Loop}
		FileClose $0
	${EndIf}
	${If} $3 == ""
	${AndIf} $OtherCount <> 0                                              ; the list itself was not read to its end
		StrCpy $3 "yours.txt"
	${EndIf}
	StrCpy $0 $3
	Pop $3
	Pop $2
	Pop $1
	Exch $0
FunctionEnd

; ---------------------------------------------------------------------- when and whether

; A path as Windows writes it out in full, without a slash at its end. In and out: the path.
Function PlainPath
	Exch $0
	Push $1
	Push $2
	System::Call 'kernel32::GetFullPathNameW(w r0, i ${NSIS_MAX_STRLEN}, w.r1, p 0) i.r2'
	${If} $2 > 0
		StrCpy $0 $1
		System::Call 'kernel32::GetLongPathNameW(w r0, w.r1, i ${NSIS_MAX_STRLEN}) i.r2'
		${If} $2 > 0
			StrCpy $0 $1
		${EndIf}
	${EndIf}
	StrCpy $1 $0 1 -1
	${If} $1 == "\"
		StrCpy $0 $0 -1
	${EndIf}
	Pop $2
	Pop $1
	Exch $0
FunctionEnd

; The other game is the one in this folder. In: the folder, or nothing for none.
Function SetOther
	Exch $0
	StrCpy $Other ""
	StrCpy $OtherGoes 0
	StrCpy $OtherSets 0
	StrCpy $OtherWorlds 0
	StrCpy $OtherForeign 0
	${If} $0 != ""
		Push $0
		Call PlainPath
		Pop $Other
		Push $Other
		Call SerialOf
		Pop $OtherSerial
		${If} $OtherSerial > ${SERIAL}                                 ; this file does not know what a newer one has
			StrCpy $Other ""
		${Else}
			Call ReadOther
		${EndIf}
	${EndIf}
	Pop $0
FunctionEnd

; What is possible with the other game when this one goes into a folder? In: the folder. Out: $CanTake, 1 if its settings can be taken along.
Function AskOther
	Exch $0
	StrCpy $CanTake 0
	Push $0
	Call PlainPath
	Pop $0
	${If} $Other != ""
	${AndIf} $0 != $Other
		${If} ${FileExists} "$Other\openttd.cfg"
		${AndIfNot} ${FileExists} "$0\openttd.cfg"
			StrCpy $CanTake 1
		${EndIf}
	${EndIf}
	Pop $0
FunctionEnd

; After everything lies there: what the player has made is taken along.
Function HandleOther
	Push $0
	${If} $TakeIt = 0
		Pop $0
		Return
	${EndIf}
	SetDetailsPrint textonly
	DetailPrint "Your files are being taken along"
	SetDetailsPrint none
	StrCpy $Target $INSTDIR
	Call ReadOther                                                         ; once more, because it may have been played since
	Call TakeFiles
	Pop $0
	${If} $TakeIt = 2
	${OrIf} $0 != ""
		StrCpy $OtherSaid "Not all settings of the other game could be taken along. It stays as it is in $Other."
	${Else}
		StrCpy $OtherSaid "It has the settings of your other game, which stays as it is in $Other, with its saved games."
	${EndIf}
	Pop $0
FunctionEnd
