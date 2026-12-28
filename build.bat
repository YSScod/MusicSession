@echo off
cd /d C:\Symbian\Projects\MyGame\group
set EPOCROOT=\N-Gages-SDK\sdk\sdk\6.1\Series60\
set PERL5LIB=C:\Perl\lib
set PATH=C:\Perl\bin;C:\N-Gages-SDK\sdk\sdk\6.1\Shared\EPOC32\Tools;C:\N-Gages-SDK\sdk\sdk\6.1\Series60\Epoc32\Tools;C:\Symbian\6.1\Shared\epoc32\gcc\arm-epoc-pe\bin;C:\Program Files (x86)\Microsoft Visual Studio\VC98\Bin;%PATH%

echo === STEP 1: bldmake bldfiles ===
perl C:\N-Gages-SDK\sdk\sdk\6.1\Shared\EPOC32\Tools\bldmake.pl bldfiles
echo BLDMAKE_EXIT=%ERRORLEVEL%

echo === STEP 2: makmake ARMI ===
perl C:\N-Gages-SDK\sdk\sdk\6.1\Shared\EPOC32\Tools\makmake.pl MyGame.mmp ARMI
echo MAKMAKE_EXIT=%ERRORLEVEL%

echo === STEP 3: nmake build armi urel ===
nmake -nologo -f MYGAME.ARMI CFG=UREL
echo NMAKE_EXIT=%ERRORLEVEL%

echo === STEP 4: makesis create MyGame.sis ===
echo === STEP 4: bmconv and aiftool build MUSICSESSION.AIF ===
cd /d C:\Symbian\Projects\MyGame\data
bmconv /q mygame.mbm /c12icon44.bmp /1icon44_mask.bmp /c12icon42.bmp /1icon42_mask.bmp
echo BMCONV_EXIT=%ERRORLEVEL%
call aiftool MyGameAif mygame.mbm
echo AIFTOOL_EXIT=%ERRORLEVEL%
copy /Y MyGameAif.aif C:\N-Gages-SDK\sdk\sdk\6.1\Series60\Epoc32\Release\armi\urel\MUSICSESSION.AIF >nul
cd /d C:\Symbian\Projects\MyGame\group

echo === STEP 5: makesis create MusicSession.sis ===
makesis C:\Symbian\Projects\MyGame\data\MyGame.pkg C:\Symbian\Projects\MyGame\MusicSession.sis
echo MAKESIS_EXIT=%ERRORLEVEL%
