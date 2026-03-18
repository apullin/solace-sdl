# Microsoft Developer Studio Project File - Name="solace" - Package Owner=<4>
# Microsoft Developer Studio Generated Build File, Format Version 6.00
# ** DO NOT EDIT **

# TARGTYPE "Win32 (x86) Application" 0x0101

CFG=solace - Win32 Debug
!MESSAGE This is not a valid makefile. To build this project using NMAKE,
!MESSAGE use the Export Makefile command and run
!MESSAGE 
!MESSAGE NMAKE /f "solace.mak".
!MESSAGE 
!MESSAGE You can specify a configuration when running NMAKE
!MESSAGE by defining the macro CFG on the command line. For example:
!MESSAGE 
!MESSAGE NMAKE /f "solace.mak" CFG="solace - Win32 Debug"
!MESSAGE 
!MESSAGE Possible choices for configuration are:
!MESSAGE 
!MESSAGE "solace - Win32 Release" (based on "Win32 (x86) Application")
!MESSAGE "solace - Win32 Debug" (based on "Win32 (x86) Application")
!MESSAGE 

# Begin Project
# PROP AllowPerConfigDependencies 0
# PROP Scc_ProjName ""
# PROP Scc_LocalPath ""
CPP=cl.exe
MTL=midl.exe
RSC=rc.exe

!IF  "$(CFG)" == "solace - Win32 Release"

# PROP BASE Use_MFC 0
# PROP BASE Use_Debug_Libraries 0
# PROP BASE Output_Dir "Release"
# PROP BASE Intermediate_Dir "Release"
# PROP BASE Target_Dir ""
# PROP Use_MFC 0
# PROP Use_Debug_Libraries 0
# PROP Output_Dir "Release"
# PROP Intermediate_Dir "Release"
# PROP Ignore_Export_Lib 0
# PROP Target_Dir ""
# ADD BASE CPP /nologo /W3 /GX /O2 /D "WIN32" /D "NDEBUG" /D "_WINDOWS" /D "_MBCS" /YX /FD /c
# ADD CPP /nologo /W3 /GX /O2 /D "WIN32" /D "NDEBUG" /D "_WINDOWS" /D "_MBCS" /FAcs /FR /YX /FD /c
# ADD BASE MTL /nologo /D "NDEBUG" /mktyplib203 /win32
# ADD MTL /nologo /D "NDEBUG" /mktyplib203 /win32
# ADD BASE RSC /l 0x409 /d "NDEBUG"
# ADD RSC /l 0x409 /d "NDEBUG"
BSC32=bscmake.exe
# ADD BASE BSC32 /nologo
# ADD BSC32 /nologo
LINK32=link.exe
# ADD BASE LINK32 kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib odbc32.lib odbccp32.lib /nologo /subsystem:windows /machine:I386
# ADD LINK32 kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib odbc32.lib odbccp32.lib winmm.lib comctl32.lib /nologo /subsystem:windows /machine:I386

!ELSEIF  "$(CFG)" == "solace - Win32 Debug"

# PROP BASE Use_MFC 0
# PROP BASE Use_Debug_Libraries 1
# PROP BASE Output_Dir "Debug"
# PROP BASE Intermediate_Dir "Debug"
# PROP BASE Target_Dir ""
# PROP Use_MFC 0
# PROP Use_Debug_Libraries 1
# PROP Output_Dir "Debug"
# PROP Intermediate_Dir "Debug"
# PROP Ignore_Export_Lib 0
# PROP Target_Dir ""
# ADD BASE CPP /nologo /W3 /Gm /GX /ZI /Od /D "WIN32" /D "_DEBUG" /D "_WINDOWS" /D "_MBCS" /YX /FD /GZ /c
# ADD CPP /nologo /W3 /Gm /GX /Zi /Od /D "WIN32" /D "_DEBUG" /D "_WINDOWS" /D "_MBCS" /FR /YX /FD /GZ /c
# ADD BASE MTL /nologo /D "_DEBUG" /mktyplib203 /win32
# ADD MTL /nologo /D "_DEBUG" /mktyplib203 /win32
# ADD BASE RSC /l 0x409 /d "_DEBUG"
# ADD RSC /l 0x409 /d "_DEBUG"
BSC32=bscmake.exe
# ADD BASE BSC32 /nologo
# ADD BSC32 /nologo
LINK32=link.exe
# ADD BASE LINK32 kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib odbc32.lib odbccp32.lib /nologo /subsystem:windows /debug /machine:I386 /pdbtype:sept
# ADD LINK32 kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib odbc32.lib odbccp32.lib winmm.lib comctl32.lib /nologo /subsystem:windows /debug /machine:I386
# SUBTRACT LINK32 /profile /map

!ENDIF 

# Begin Target

# Name "solace - Win32 Release"
# Name "solace - Win32 Debug"
# Begin Group "Source Files"

# PROP Default_Filter "cpp;c;cxx;rc;def;r;odl;idl;hpj;bat"
# Begin Source File

SOURCE=.\src\audio.c
# End Source File
# Begin Source File

SOURCE=.\src\charset_6574.c
# End Source File
# Begin Source File

SOURCE=.\src\charset_6575.c
# End Source File
# Begin Source File

SOURCE=.\src\charset_devanagri.c
# End Source File
# Begin Source File

SOURCE=.\src\charset_dzonkha.c
# End Source File
# Begin Source File

SOURCE=.\src\Debug.c
# End Source File
# Begin Source File

SOURCE=.\src\debugger.c
# End Source File
# Begin Source File

SOURCE=.\src\emt_traps.c
# End Source File
# Begin Source File

SOURCE=.\src\hexfile.c
# End Source File
# Begin Source File

SOURCE=.\src\scheduler.c
# End Source File
# Begin Source File

SOURCE=.\src\script.c
# End Source File
# Begin Source File

SOURCE=.\src\solace.c
# End Source File
# Begin Source File

SOURCE=.\src\solos_rom_cpm.c
# End Source File
# Begin Source File

SOURCE=.\src\srcdbg.c
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_ns_cpm.c
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_nsdos_52dq.c
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_svdlib.c
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_svhlib.c
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_svn.c
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_svnlib.c
# End Source File
# Begin Source File

SOURCE=.\src\vtape.c
# End Source File
# Begin Source File

SOURCE=.\src\winaudio.c
# End Source File
# Begin Source File

SOURCE=.\src\windbg.c
# End Source File
# Begin Source File

SOURCE=.\src\windbg_cmd.c
# End Source File
# Begin Source File

SOURCE=.\src\windbg_dasm.c
# End Source File
# Begin Source File

SOURCE=.\src\windbg_log.c
# End Source File
# Begin Source File

SOURCE=.\src\windbg_mem.c
# End Source File
# Begin Source File

SOURCE=.\src\windbg_reg.c
# End Source File
# Begin Source File

SOURCE=.\src\windisk.c
# End Source File
# Begin Source File

SOURCE=.\src\winmain.c
# End Source File
# Begin Source File

SOURCE=.\src\winmain_kb.c
# End Source File
# Begin Source File

SOURCE=.\src\winmain_screen.c
# End Source File
# Begin Source File

SOURCE=.\src\winmain_toolbar.c
# End Source File
# Begin Source File

SOURCE=.\src\winopts.c
# End Source File
# Begin Source File

SOURCE=.\src\wintape.c
# End Source File
# Begin Source File

SOURCE=.\src\Z80.c
# End Source File
# End Group
# Begin Group "Header Files"

# PROP Default_Filter "h;hpp;hxx;hm;inl"
# Begin Source File

SOURCE=.\src\Codes.h
# End Source File
# Begin Source File

SOURCE=.\src\resource.h
# End Source File
# Begin Source File

SOURCE=.\src\solace.h
# End Source File
# Begin Source File

SOURCE=.\src\Tables.h
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_svh.h
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_svh_lib.h
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_svn.h
# End Source File
# Begin Source File

SOURCE=.\src\vdisk_svnlib.h
# End Source File
# Begin Source File

SOURCE=.\src\Z80.h
# End Source File
# End Group
# Begin Group "Resource Files"

# PROP Default_Filter "ico;cur;bmp;dlg;rc2;rct;bin;rgs;gif;jpg;jpeg;jpe"
# Begin Source File

SOURCE=.\src\icon1.ico
# End Source File
# Begin Source File

SOURCE=.\src\icon2.ico
# End Source File
# Begin Source File

SOURCE=.\src\solace.rc
# End Source File
# Begin Source File

SOURCE=.\src\toolbar.bmp
# End Source File
# End Group
# End Target
# End Project
