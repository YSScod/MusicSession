#include <e32std.h>
#include <e32keys.h>
#include <coemain.h>
#include <fbs.h>
#include <f32file.h>
#include <eikenv.h>
#include <vibractrl.h>

#include "..\inc\MyGameView.h"

_LIT(KSettingsPath, "C:\\System\\Apps\\MusicSession\\settings.cfg");
_LIT(KDemoScorePath, "C:\\System\\Apps\\MusicSession\\demo_score.dat");
_LIT(KScoreFileName, "score.dat");
_LIT(KKeyConfigDir, "C:\\System\\Apps\\MusicSession\\");

struct TSettingsData
    {
    TInt iKeyScanCodes[4];
    TInt iVolumeLevel;
    TInt32 iAudioOffsetMs;
    };

struct TSongScoreData
    {
    TInt32 iBestScores[4];
    TInt iBestRanks[4];
    };
_LIT(KSongsDirMS_E, "E:\\MusicSession\\Songs\\");
_LIT(KSongsDirMS_C, "C:\\MusicSession\\Songs\\");
_LIT(KRootDirMS_E, "E:\\MusicSession\\");
_LIT(KMaskTxt, "*.txt");
_LIT(KMaskWav, "*.wav");
_LIT(KMaskMid, "*.mid");

const TInt KScreenWidth = 176;
const TInt KScreenHeight = 208;
const TInt KHudHeight = 18;
const TInt KFretLeft = 16;
const TInt KFretWidth = 144;
const TInt KLaneWidth = 36;
const TInt KHitZoneY = 175;

CMyGameView* CMyGameView::NewL()
    {
    CMyGameView* self = NewLC();
    CleanupStack::Pop();
    return self;
    }

CMyGameView* CMyGameView::NewLC()
    {
    CMyGameView* self = new (ELeave) CMyGameView();
    CleanupStack::PushL(self);
    self->ConstructL();
    return self;
    }

CMyGameView::CMyGameView()
    : iBackBuffer(NULL),
      iBackDevice(NULL),
      iBackGc(NULL),
      iTimer(NULL),
      iAudioPlayer(NULL),
      iAudioReady(EFalse),
      iPreferMidi(EFalse),
      iIsMidiAudio(EFalse),
      iNoteCount(0),
      iStartTick(0),
      iSongTimeMs(0),
      iIsPlaying(EFalse),
      iState(EStateSplash),
      iScore(0),
      iCombo(0),
      iMaxCombo(0),
      iPerfectCount(0),
      iGoodCount(0),
      iMissCount(0),
      iFeedbackColor(KRgbWhite),
      iFeedbackTimer(0),
      iVolumeLevel(4),
      iVolumeBannerTimer(0),
      iAudioOffsetMs(0),
      iPauseTick(0),
      iPauseSelection(0),
      iNewHighScore(EFalse),
      iSongCount(0),
      iSelectedSong(0),
      iSongScroll(0),
      iDifficulty(EDiffMedium),
      iConfigStep(0),
      iAboutScrollOffset(0),
      iPrevState(EStateSongSelect),
      iSplashStage(0),
      iSplashAlpha(0),
      iSplashPhase(0),
      iSplashTimer(0),
      iStarEnergy(0),
      iStarActive(EFalse),
      iStarDrainCounter(0),
      iVibraLoaded(EFalse),
      iVibraControl(NULL)
    {
    iKeyScanCodes[0] = EStdKeyLeftArrow;
    iKeyScanCodes[1] = EStdKeyRightArrow;
    iKeyScanCodes[2] = '5';
    iKeyScanCodes[3] = '7';

    for (TInt i = 0; i < 4; i++)
        {
        iLanePressed[i] = EFalse;
        iHitFlash[i] = 0;
        iBestScores[i] = 0;
        iBestRanks[i] = '-';
        }
    }

void CMyGameView::ConstructL()
    {
    CreateWindowL();
    SetExtentToWholeScreen();

    // Load saved settings (keys, volume, audio offset)
    LoadSettings();

    // Try dynamic loading of vibractrl.dll without crashing on unsupported devices
    iVibraLoaded = (iVibraLib.Load(_L("vibractrl.dll")) == KErrNone);
    if (iVibraLoaded)
        {
        typedef CVibraControl* (*TVibraNewL)();
        TLibraryFunction newLFunc = iVibraLib.Lookup(2); // VibraFactory::NewL()
        if (newLFunc)
            {
            TVibraNewL factoryNewL = reinterpret_cast<TVibraNewL>(newLFunc);
            TRAPD(vErr, iVibraControl = factoryNewL(););
            if (vErr != KErrNone)
                {
                iVibraControl = NULL;
                }
            }
        }

    // --- Double buffer: off-screen bitmap 176x208 (native display mode) ---
    iBackBuffer = new (ELeave) CFbsBitmap();
    TDisplayMode displayMode = iEikonEnv->ScreenDevice()->DisplayMode();
    User::LeaveIfError(iBackBuffer->Create(TSize(KScreenWidth, KScreenHeight), displayMode));

    iBackDevice = CFbsBitmapDevice::NewL(iBackBuffer);
    CleanupStack::PushL(iBackDevice);
    TInt err = iBackDevice->CreateContext(iBackGc);
    CleanupStack::Pop(); // iBackDevice
    User::LeaveIfError(err);

    // Pre-scan songs in background and start N-Gage style splash sequence
    ScanSongs();
    iState = EStateSplash;
    iSplashStage = 0;
    iSplashAlpha = 0;
    iSplashPhase = 0;
    iSplashTimer = 0;

    DrawCurrentState();
    ActivateL();

    // --- Timer for animation (~30 fps) ---
    iTimer = CPeriodic::NewL(CActive::EPriorityStandard);
    iTimer->Start(33000, 33000, TCallBack(TimerCallback, this));
    }

CMyGameView::~CMyGameView()
    {
    if (iTimer)
        {
        iTimer->Cancel();
        delete iTimer;
        iTimer = NULL;
        }

    StopAudio();

    delete iVibraControl;
    iVibraControl = NULL;
    if (iVibraLoaded)
        {
        iVibraLib.Close();
        iVibraLoaded = EFalse;
        }

    delete iBackGc;
    iBackGc = NULL;

    delete iBackDevice;
    iBackDevice = NULL;

    delete iBackBuffer;
    iBackBuffer = NULL;
    }

void CMyGameView::StopAudio()
    {
    if (iAudioPlayer)
        {
        if (iAudioReady)
            {
            iAudioPlayer->Stop();
            }
        delete iAudioPlayer;
        iAudioPlayer = NULL;
        }
    iAudioReady = EFalse;
    }

void CMyGameView::TriggerVibrate(TInt aDurationMs)
    {
    if (!iVibraLoaded || !iVibraControl || aDurationMs <= 0)
        {
        return;
        }
    if (iVibraControl->VibraSettings() == CVibraControl::EVibraModeON)
        {
        TRAPD(err, iVibraControl->StartVibraL(static_cast<TUint16>(aDurationMs)););
        (void)err;
        }
    }

void CMyGameView::ResetGame()
    {
    iStarEnergy = 0;
    iStarActive = EFalse;
    iStarDrainCounter = 0;
    iState = EStatePlaying;
    TRAPD(err, LoadSongL(); StartSongL(););
    if (err != KErrNone)
        {
        iIsPlaying = EFalse;
        }

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::StartKeyConfig()
    {
    StopAudio();
    iIsPlaying = EFalse;
    iState = EStateKeyConfig;
    iConfigStep = 0;
    for (TInt i = 0; i < 4; i++)
        {
        iLanePressed[i] = EFalse;
        }

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::ShowSongSelect()
    {
    StopAudio();
    iIsPlaying = EFalse;
    ScanSongs();
    iState = EStateSongSelect;

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::ShowAbout()
    {
    if (iState != EStateAbout)
        {
        iPrevState = iState;
        }
    iAboutScrollOffset = 0;
    iState = EStateAbout;

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::ShowAudioOffset()
    {
    if (iState != EStateAudioOffset)
        {
        iPrevState = iState;
        }
    iState = EStateAudioOffset;

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::CycleVolume()
    {
    iVolumeLevel = (iVolumeLevel + 1) % 11;
    SaveSettings();
    ApplyAudioVolume();
    iVolumeBannerTimer = 30;

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::AdjustVolume(TInt aDelta)
    {
    iVolumeLevel += aDelta;
    if (iVolumeLevel < 0)
        {
        iVolumeLevel = 0;
        }
    if (iVolumeLevel > 10)
        {
        iVolumeLevel = 10;
        }
    SaveSettings();
    ApplyAudioVolume();
    iVolumeBannerTimer = 30;

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::CycleAudioOffset()
    {
    iAudioOffsetMs += 10;
    if (iAudioOffsetMs > 300)
        {
        iAudioOffsetMs = -300;
        }
    SaveSettings();

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::AdjustAudioOffset(TInt32 aDelta)
    {
    iAudioOffsetMs += aDelta;
    if (iAudioOffsetMs < -300)
        {
        iAudioOffsetMs = -300;
        }
    if (iAudioOffsetMs > 300)
        {
        iAudioOffsetMs = 300;
        }
    SaveSettings();

    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::TogglePause()
    {
    if (iState == EStatePlaying)
        {
        EnterPause();
        }
    else if (iState == EStatePaused)
        {
        ResumeFromPause();
        }
    }

void CMyGameView::EnterPause()
    {
    if (iState != EStatePlaying)
        {
        return;
        }
    iState = EStatePaused;
    iPauseTick = User::TickCount();
    iPauseSelection = 0;
    if (iAudioPlayer && iAudioReady)
        {
        iAudioPlayer->Stop();
        }
    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::ResumeFromPause()
    {
    if (iState != EStatePaused)
        {
        return;
        }
    iStartTick += (User::TickCount() - iPauseTick);
    iState = EStatePlaying;
    if (iAudioPlayer && iAudioReady)
        {
        iAudioPlayer->Play();
        }
    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::ApplyAudioVolume()
    {
    if (iAudioPlayer && iAudioReady)
        {
        TInt realVol = (iAudioPlayer->MaxVolume() * iVolumeLevel) / 10;
        iAudioPlayer->SetVolume(realVol);
        }
    }

void CMyGameView::Draw(const TRect& aRect) const
    {
    CWindowGc& gc = SystemGc();
    gc.Clear(aRect);
    if (iBackBuffer)
        {
        gc.BitBlt(aRect.iTl, iBackBuffer, aRect);
        }
    }

TKeyResponse CMyGameView::OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType)
    {
    if (iState == EStateSplash)
        {
        if (aType == EEventKeyDown)
            {
            if (aKeyEvent.iScanCode == '5' || aKeyEvent.iScanCode == EStdKeyDevice3)
                {
                if (iSplashPhase != 2)
                    {
                    iSplashPhase = 2;
                    }
                return EKeyWasConsumed;
                }
            }
        return EKeyWasNotConsumed;
        }

    if (iState == EStateKeyConfig)
        {
        if (aType == EEventKeyDown)
            {
            if (aKeyEvent.iScanCode == EStdKeyDevice0 || aKeyEvent.iScanCode == EStdKeyDevice1)
                {
                return EKeyWasNotConsumed;
                }

            iKeyScanCodes[iConfigStep] = aKeyEvent.iScanCode;
            iConfigStep++;

            if (iConfigStep >= 4)
                {
                SaveSettings();
                iState = EStateSongSelect;
                }
            DrawCurrentState();
            DrawNow();
            return EKeyWasConsumed;
            }
        return EKeyWasNotConsumed;
        }

    // Volume control (* / #) in any non-config state, unless bound to a lane in Playing state
    if (aType == EEventKeyDown)
        {
        TBool boundToLane = EFalse;
        if (iState == EStatePlaying)
            {
            for (TInt k = 0; k < 4; k++)
                {
                if (iKeyScanCodes[k] == aKeyEvent.iScanCode)
                    {
                    boundToLane = ETrue;
                    break;
                    }
                }
            }

        if (!boundToLane)
            {
            if (aKeyEvent.iScanCode == EStdKeyNkpAsterisk || aKeyEvent.iScanCode == '*')
                {
                AdjustVolume(-1);
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyHash || aKeyEvent.iScanCode == '#')
                {
                AdjustVolume(1);
                return EKeyWasConsumed;
                }
            }
        }

    if (iState == EStateAbout)
        {
        if (aType == EEventKeyDown)
            {
            const TInt KAboutTotalLines = 25;
            const TInt KAboutVisibleLines = 11;
            const TInt KAboutMaxScroll = KAboutTotalLines - KAboutVisibleLines;

            if (aKeyEvent.iScanCode == EStdKeyUpArrow)
                {
                if (iAboutScrollOffset > 0)
                    {
                    iAboutScrollOffset--;
                    DrawCurrentState();
                    DrawNow();
                    }
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyDownArrow)
                {
                if (iAboutScrollOffset < KAboutMaxScroll)
                    {
                    iAboutScrollOffset++;
                    DrawCurrentState();
                    DrawNow();
                    }
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyBackspace ||
                aKeyEvent.iScanCode == EStdKeyDevice3 ||
                aKeyEvent.iScanCode == '5' ||
                aKeyEvent.iScanCode == EStdKeyDevice0 ||
                aKeyEvent.iScanCode == EStdKeyDevice1)
                {
                iState = iPrevState;
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            }
        return EKeyWasNotConsumed;
        }

    if (iState == EStateAudioOffset)
        {
        if (aType == EEventKeyDown)
            {
            if (aKeyEvent.iScanCode == EStdKeyLeftArrow || aKeyEvent.iScanCode == '1')
                {
                iAudioOffsetMs -= 10;
                if (iAudioOffsetMs < -300)
                    {
                    iAudioOffsetMs = -300;
                    }
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyRightArrow || aKeyEvent.iScanCode == '3')
                {
                iAudioOffsetMs += 10;
                if (iAudioOffsetMs > 300)
                    {
                    iAudioOffsetMs = 300;
                    }
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyDevice3 ||
                aKeyEvent.iScanCode == '5' ||
                aKeyEvent.iScanCode == EStdKeyBackspace)
                {
                SaveSettings();
                iState = iPrevState;
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            }
        return EKeyWasNotConsumed;
        }

    if (iState == EStateSongSelect)
        {
        if (aType == EEventKeyDown)
            {
            if (aKeyEvent.iScanCode == EStdKeyUpArrow)
                {
                if (iSongCount > 0)
                    {
                    iSelectedSong = (iSelectedSong > 0) ? (iSelectedSong - 1) : (iSongCount - 1);
                    if (iSelectedSong < iSongScroll)
                        {
                        iSongScroll = iSelectedSong;
                        }
                    else if (iSelectedSong >= iSongScroll + 5)
                        {
                        iSongScroll = iSelectedSong - 4;
                        }
                    LoadSongScores();
                    DrawCurrentState();
                    DrawNow();
                    }
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyDownArrow)
                {
                if (iSongCount > 0)
                    {
                    iSelectedSong = (iSelectedSong + 1) % iSongCount;
                    if (iSelectedSong < iSongScroll)
                        {
                        iSongScroll = iSelectedSong;
                        }
                    else if (iSelectedSong >= iSongScroll + 5)
                        {
                        iSongScroll = iSelectedSong - 4;
                        }
                    LoadSongScores();
                    DrawCurrentState();
                    DrawNow();
                    }
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == '1')
                {
                AdjustAudioOffset(-10);
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == '3')
                {
                AdjustAudioOffset(10);
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == '0')
                {
                iPreferMidi = !iPreferMidi;
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyLeftArrow)
                {
                iDifficulty = (iDifficulty + 3) % 4;
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyRightArrow)
                {
                iDifficulty = (iDifficulty + 1) % 4;
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyDevice3 || aKeyEvent.iScanCode == '5')
                {
                ResetGame();
                return EKeyWasConsumed;
                }
            }
        return EKeyWasNotConsumed;
        }

    if (iState == EStatePaused)
        {
        if (aType == EEventKeyDown)
            {
            if (aKeyEvent.iScanCode == EStdKeyUpArrow)
                {
                iPauseSelection = (iPauseSelection + 2) % 3;
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyDownArrow)
                {
                iPauseSelection = (iPauseSelection + 1) % 3;
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyBackspace)
                {
                ResumeFromPause();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == EStdKeyDevice3 || aKeyEvent.iScanCode == '5')
                {
                if (iPauseSelection == 0)
                    {
                    ResumeFromPause();
                    }
                else if (iPauseSelection == 1)
                    {
                    ResetGame();
                    }
                else
                    {
                    ShowSongSelect();
                    }
                return EKeyWasConsumed;
                }
            }
        return EKeyWasNotConsumed;
        }

    if (iState == EStateResults)
        {
        if (aType == EEventKeyDown)
            {
            if (aKeyEvent.iScanCode == '5')
                {
                ResetGame();
                return EKeyWasConsumed;
                }
            if (aKeyEvent.iScanCode == '7')
                {
                iIsPlaying = EFalse;
                iState = EStateSongSelect;
                DrawCurrentState();
                DrawNow();
                return EKeyWasConsumed;
                }
            }
        return EKeyWasNotConsumed;
        }

    if (iState == EStatePlaying && aType == EEventKeyDown && aKeyEvent.iScanCode == EStdKeyBackspace)
        {
        EnterPause();
        return EKeyWasConsumed;
        }

    if (iState == EStatePlaying && aType == EEventKeyDown &&
        (aKeyEvent.iScanCode == EStdKeyDevice3 || aKeyEvent.iScanCode == '0'))
        {
        TBool boundToLane = EFalse;
        for (TInt k = 0; k < 4; k++)
            {
            if (iKeyScanCodes[k] == aKeyEvent.iScanCode)
                {
                boundToLane = ETrue;
                break;
                }
            }
        if (!boundToLane && !iStarActive && iStarEnergy >= 50)
            {
            iStarActive = ETrue;
            iStarDrainCounter = 0;
            TriggerVibrate(120);
            iFeedbackText.Copy(_L("OVERDRIVE! 2X"));
            iFeedbackColor = TRgb(0, 220, 255);
            iFeedbackTimer = 25;
            DrawCurrentState();
            DrawNow();
            return EKeyWasConsumed;
            }
        }

    if (iState == EStatePlaying && (aType == EEventKeyDown || aType == EEventKeyUp))
        {
        for (TInt lane = 0; lane < 4; lane++)
            {
            if (aKeyEvent.iScanCode == iKeyScanCodes[lane])
                {
                if (aType == EEventKeyDown)
                    {
                    if (!iLanePressed[lane])
                        {
                        iLanePressed[lane] = ETrue;
                        HandleLanePress(lane);
                        }
                    }
                else
                    {
                    iLanePressed[lane] = EFalse;
                    for (TInt i = 0; i < iNoteCount; i++)
                        {
                        if (iNotes[i].iHolding && iNotes[i].iLane == lane)
                            {
                            iNotes[i].iHolding = EFalse;
                            iNotes[i].iHoldFinished = ETrue;
                            }
                        }
                    }
                return EKeyWasConsumed;
                }
            }
        }

    return EKeyWasNotConsumed;
    }

TInt CMyGameView::TimerCallback(TAny* aPtr)
    {
    CMyGameView* self = static_cast<CMyGameView*>(aPtr);
    self->UpdateNotes();
    return 1;
    }

void CMyGameView::ScanSongs()
    {
    iCoeEnv->FsSession().MkDirAll(KSongsDirMS_C);

    iSongCount = 0;
    iSelectedSong = 0;
    iSongScroll = 0;

    iSongNames[0].Copy(_L("Demo Track"));
    iSongPaths[0].Zero();
    iSongCount = 1;

    TFileName dummyTxt;
    if (FindFirstFileByMask(KRootDirMS_E, KMaskTxt, dummyTxt) && iSongCount < KMaxSongs)
        {
        iSongNames[iSongCount].Copy(_L("MusicSession (Root)"));
        iSongPaths[iSongCount].Copy(KRootDirMS_E);
        iSongCount++;
        }

    ScanSongsInDir(KSongsDirMS_E);
    ScanSongsInDir(KSongsDirMS_C);
    LoadSongScores();
    }

void CMyGameView::ScanSongsInDir(const TDesC& aBaseDir)
    {
    CDir* dirList = NULL;
    if (iCoeEnv->FsSession().GetDir(aBaseDir, KEntryAttDir, ESortByName, dirList) == KErrNone && dirList)
        {
        for (TInt i = 0; i < dirList->Count() && iSongCount < KMaxSongs; i++)
            {
            const TEntry& entry = (*dirList)[i];
            if (entry.IsDir())
                {
                iSongNames[iSongCount].Copy(entry.iName.Left(64));
                iSongPaths[iSongCount].Copy(aBaseDir);
                iSongPaths[iSongCount].Append(entry.iName);
                iSongPaths[iSongCount].Append(_L("\\"));
                iSongCount++;
                }
            }
        delete dirList;
        }
    }

TBool CMyGameView::FindFirstFileByMask(const TDesC& aDir, const TDesC& aMask, TFileName& aOutPath)
    {
    if (aDir.Length() == 0)
        {
        return EFalse;
        }

    TFileName searchMask;
    searchMask.Copy(aDir);
    searchMask.Append(aMask);

    CDir* fileList = NULL;
    TBool found = EFalse;
    if (iCoeEnv->FsSession().GetDir(searchMask, KEntryAttNormal, ESortByName, fileList) == KErrNone && fileList)
        {
        if (fileList->Count() > 0)
            {
            aOutPath.Copy(aDir);
            aOutPath.Append((*fileList)[0].iName);
            found = ETrue;
            }
        delete fileList;
        }
    return found;
    }

void CMyGameView::LoadSongL()
    {
    iNoteCount = 0;

    TFileName txtPath;
    TBool hasTxt = EFalse;
    if (iSelectedSong >= 0 && iSelectedSong < iSongCount && iSongPaths[iSelectedSong].Length() > 0)
        {
        hasTxt = FindFirstFileByMask(iSongPaths[iSelectedSong], KMaskTxt, txtPath);
        }

    if (hasTxt)
        {
        RFs fs;
        User::LeaveIfError(fs.Connect());
        CleanupClosePushL(fs);

        RFile file;
        if (file.Open(fs, txtPath, EFileRead) == KErrNone)
            {
            CleanupClosePushL(file);
            TInt fileSize = 0;
            User::LeaveIfError(file.Size(fileSize));
            if (fileSize > 0)
                {
                HBufC8* buf = HBufC8::NewLC(fileSize);
                TPtr8 ptr = buf->Des();
                User::LeaveIfError(file.Read(ptr));

                TPtrC8 targetSec;
                switch (iDifficulty)
                    {
                    case EDiffEasy:   targetSec.Set(_L8("[Easy]")); break;
                    case EDiffMedium: targetSec.Set(_L8("[Medium]")); break;
                    case EDiffHard:   targetSec.Set(_L8("[Hard]")); break;
                    default:          targetSec.Set(_L8("[Expert]")); break;
                    }

                TBool hasSections = EFalse;
                for (TInt pass = 0; pass < 2 && iNoteCount == 0; pass++)
                    {
                    TBool inSection = (pass == 0);
                    TBool loadedFirstSec = EFalse;
                    TInt pos = 0;
                    TInt len = ptr.Length();

                    while (pos < len && iNoteCount < KMaxNotes)
                        {
                        TInt lineEnd = pos;
                        while (lineEnd < len && ptr[lineEnd] != '\n' && ptr[lineEnd] != '\r')
                            {
                            lineEnd++;
                            }

                        TPtrC8 line(ptr.Mid(pos, lineEnd - pos));
                        TLex8 lex(line);
                        lex.SkipSpace();
                        if (!lex.Eos() && lex.Peek() != '#')
                            {
                            if (lex.Peek() == '[')
                                {
                                hasSections = ETrue;
                                TPtrC8 trimmed = lex.Remainder();
                                TInt tlen = trimmed.Length();
                                while (tlen > 0 && (trimmed[tlen - 1] == ' ' || trimmed[tlen - 1] == '\t'))
                                    {
                                    tlen--;
                                    }
                                TPtrC8 secHdr = trimmed.Left(tlen);
                                if (pass == 0)
                                    {
                                    inSection = (secHdr.CompareF(targetSec) == 0);
                                    }
                                else
                                    {
                                    inSection = !loadedFirstSec;
                                    loadedFirstSec = ETrue;
                                    }
                                }
                            else if (inSection)
                                {
                                TInt32 timeMs = 0;
                                TInt lane = 0;
                                if (lex.Val(timeMs) == KErrNone)
                                    {
                                    lex.SkipSpace();
                                    if (lex.Val(lane) == KErrNone && timeMs >= 0 && lane >= 0 && lane < 4)
                                        {
                                        TInt32 durationMs = 0;
                                        lex.SkipSpace();
                                        if (!lex.Eos() && (lex.Val(durationMs) != KErrNone || durationMs < 0))
                                            {
                                            durationMs = 0;
                                            }
                                        iNotes[iNoteCount].iTimeMs = timeMs;
                                        iNotes[iNoteCount].iDurationMs = durationMs;
                                        iNotes[iNoteCount].iLane = lane;
                                        iNotes[iNoteCount].iHit = EFalse;
                                        iNotes[iNoteCount].iMissed = EFalse;
                                        iNotes[iNoteCount].iHolding = EFalse;
                                        iNotes[iNoteCount].iHoldFinished = EFalse;
                                        iNoteCount++;
                                        }
                                    }
                                }
                            }

                        pos = lineEnd;
                        while (pos < len && (ptr[pos] == '\n' || ptr[pos] == '\r'))
                            {
                            pos++;
                            }
                        }

                    if (!hasSections)
                        {
                        break;
                        }
                    }

                CleanupStack::PopAndDestroy(buf);
                }
            CleanupStack::PopAndDestroy(&file);
            }

        CleanupStack::PopAndDestroy(&fs);
        }

    // Fallback demo pattern (32 notes, 500 ms interval starting at 2000 ms)
    if (iNoteCount == 0)
        {
        for (TInt i = 0; i < 32 && iNoteCount < KMaxNotes; i++)
            {
            iNotes[iNoteCount].iTimeMs = 2000 + i * 500;
            iNotes[iNoteCount].iDurationMs = 0;
            iNotes[iNoteCount].iLane = (i + (i / 4)) % 4;
            iNotes[iNoteCount].iHit = EFalse;
            iNotes[iNoteCount].iMissed = EFalse;
            iNotes[iNoteCount].iHolding = EFalse;
            iNotes[iNoteCount].iHoldFinished = EFalse;
            iNoteCount++;
            }
        }
    }

void CMyGameView::StartSongL()
    {
    StopAudio();

    iIsPlaying = EFalse;
    iState = EStatePlaying;
    iSongTimeMs = 0;
    iScore = 0;
    iCombo = 0;
    iMaxCombo = 0;
    iPerfectCount = 0;
    iGoodCount = 0;
    iMissCount = 0;
    iNewHighScore = EFalse;
    iStarEnergy = 0;
    iStarActive = EFalse;
    iStarDrainCounter = 0;
    iFeedbackText.Zero();
    iFeedbackColor = KRgbWhite;
    iFeedbackTimer = 0;
    LoadSongScores();

    for (TInt l = 0; l < 4; l++)
        {
        iLanePressed[l] = EFalse;
        iHitFlash[l] = 0;
        }

    for (TInt i = 0; i < iNoteCount; i++)
        {
        iNotes[i].iHit = EFalse;
        iNotes[i].iMissed = EFalse;
        iNotes[i].iHolding = EFalse;
        iNotes[i].iHoldFinished = EFalse;
        }

    TBool hasAudio = EFalse;
    TFileName audioPath;
    iIsMidiAudio = EFalse;
    if (iSelectedSong >= 0 && iSelectedSong < iSongCount && iSongPaths[iSelectedSong].Length() > 0)
        {
        if (iPreferMidi)
            {
            hasAudio = FindFirstFileByMask(iSongPaths[iSelectedSong], KMaskMid, audioPath);
            if (!hasAudio)
                {
                hasAudio = FindFirstFileByMask(iSongPaths[iSelectedSong], KMaskWav, audioPath);
                }
            }
        else
            {
            hasAudio = FindFirstFileByMask(iSongPaths[iSelectedSong], KMaskWav, audioPath);
            if (!hasAudio)
                {
                hasAudio = FindFirstFileByMask(iSongPaths[iSelectedSong], KMaskMid, audioPath);
                }
            }
        }

    if (hasAudio)
        {
        iIsMidiAudio = (audioPath.Length() >= 4 && audioPath.Right(4).CompareF(_L(".mid")) == 0);
        iAudioStatus.Copy(_L("INIT..."));
        TRAPD(openErr, iAudioPlayer = CMdaAudioPlayerUtility::NewFilePlayerL(audioPath, *this););
        if (openErr != KErrNone)
            {
            if (iIsMidiAudio)
                {
                iAudioStatus.Format(_L("MIDI ERR %d"), openErr);
                }
            else
                {
                iAudioStatus.Format(_L("OPEN ERR %d"), openErr);
                }
            iStartTick = User::TickCount();
            iIsPlaying = ETrue;
            }
        }
    else
        {
        iAudioStatus.Copy(_L("NO AUDIO"));
        iStartTick = User::TickCount();
        iIsPlaying = ETrue;
        }
    }

void CMyGameView::MapcInitComplete(TInt aError, const TTimeIntervalMicroSeconds& /*aDuration*/)
    {
    if (aError == KErrNone && iAudioPlayer)
        {
        iAudioReady = ETrue;
        ApplyAudioVolume();
        if (iIsMidiAudio)
            {
            iAudioStatus.Copy(_L("MIDI OK"));
            }
        else
            {
            iAudioStatus.Copy(_L("WAV OK"));
            }
        iStartTick = User::TickCount();
        iIsPlaying = ETrue;
        iAudioPlayer->Play();
        }
    else
        {
        iAudioReady = EFalse;
        if (iIsMidiAudio)
            {
            iAudioStatus.Format(_L("MIDI ERR %d"), aError);
            }
        else
            {
            iAudioStatus.Format(_L("INIT ERR %d"), aError);
            }
        iStartTick = User::TickCount();
        iIsPlaying = ETrue;
        }
    }

void CMyGameView::MapcPlayComplete(TInt aError)
    {
    if (aError != KErrNone)
        {
        iAudioStatus.Format(_L("PLAY ERR %d"), aError);
        }
    iIsPlaying = EFalse;
    iState = EStateResults;
    CheckHighScore();
    if (iBackGc)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

TInt CMyGameView::ComboMultiplier() const
    {
    TInt mult = 1 + (iCombo / 10);
    if (mult > 4)
        {
        mult = 4;
        }
    if (iStarActive)
        {
        mult *= 2;
        }
    return mult;
    }

void CMyGameView::UpdateNotes()
    {
    TBool needRedraw = EFalse;

    if (iVolumeBannerTimer > 0)
        {
        iVolumeBannerTimer--;
        needRedraw = ETrue;
        }

    if (iState == EStateSplash)
        {
        if (iSplashPhase == 0)
            {
            iSplashAlpha += 20;
            if (iSplashAlpha >= 255)
                {
                iSplashAlpha = 255;
                iSplashPhase = 1;
                iSplashTimer = 0;
                }
            }
        else if (iSplashPhase == 1)
            {
            iSplashTimer++;
            if (iSplashStage == 0 && iSplashTimer >= 35)
                {
                iSplashPhase = 2;
                }
            }
        else if (iSplashPhase == 2)
            {
            iSplashAlpha -= 24;
            if (iSplashAlpha <= 0)
                {
                iSplashAlpha = 0;
                if (iSplashStage == 0)
                    {
                    iSplashStage = 1;
                    iSplashPhase = 0;
                    iSplashTimer = 0;
                    }
                else
                    {
                    iState = EStateSongSelect;
                    }
                }
            }
        needRedraw = ETrue;
        }

    if (iState == EStatePlaying && iIsPlaying)
        {
        TUint elapsedTicks = User::TickCount() - iStartTick;
        iSongTimeMs = static_cast<TInt32>((elapsedTicks * 1000) / 64);

        for (TInt l = 0; l < 4; l++)
            {
            if (iHitFlash[l] > 0)
                {
                iHitFlash[l]--;
                }
            }

        if (iFeedbackTimer > 0)
            {
            iFeedbackTimer--;
            if (iFeedbackTimer == 0)
                {
                iFeedbackText.Zero();
                }
            }

        if (iStarActive)
            {
            iStarDrainCounter++;
            if (iStarDrainCounter >= 3)
                {
                iStarDrainCounter = 0;
                iStarEnergy--;
                if (iStarEnergy <= 0)
                    {
                    iStarEnergy = 0;
                    iStarActive = EFalse;
                    }
                }
            }

        TInt multiplier = ComboMultiplier();

        TInt32 effectiveTimeMs = iSongTimeMs - iAudioOffsetMs;

        for (TInt i = 0; i < iNoteCount; i++)
            {
            if (iNotes[i].iHolding)
                {
                if (iLanePressed[iNotes[i].iLane])
                    {
                    if (effectiveTimeMs >= iNotes[i].iTimeMs + iNotes[i].iDurationMs)
                        {
                        iNotes[i].iHolding = EFalse;
                        iNotes[i].iHoldFinished = ETrue;
                        iScore += 50 * multiplier;
                        }
                    else
                        {
                        iScore += 5 * multiplier;
                        }
                    }
                else
                    {
                    iNotes[i].iHolding = EFalse;
                    iNotes[i].iHoldFinished = ETrue;
                    }
                }

            TInt32 deltaMs = iNotes[i].iTimeMs - effectiveTimeMs;
            if (deltaMs < -150 && !iNotes[i].iHit && !iNotes[i].iMissed)
                {
                iNotes[i].iMissed = ETrue;
                iCombo = 0;
                iMissCount++;
                TriggerVibrate(60);
                iFeedbackText.Copy(_L("MISS"));
                iFeedbackColor = KRgbRed;
                iFeedbackTimer = 15;
                }
            }

        if (iNoteCount > 0 && effectiveTimeMs > iNotes[iNoteCount - 1].iTimeMs + 1500)
            {
            iIsPlaying = EFalse;
            iState = EStateResults;
            StopAudio();
            CheckHighScore();
            }

        needRedraw = ETrue;
        }

    if (needRedraw)
        {
        DrawCurrentState();
        DrawNow();
        }
    }

void CMyGameView::HandleLanePress(TInt aLane)
    {
    if (iState != EStatePlaying || !iIsPlaying)
        {
        return;
        }

    TInt bestIndex = -1;
    TInt32 bestDiff = 1000000;
    TInt32 effectiveTimeMs = iSongTimeMs - iAudioOffsetMs;

    for (TInt i = 0; i < iNoteCount; i++)
        {
        if (!iNotes[i].iHit && !iNotes[i].iMissed && iNotes[i].iLane == aLane)
            {
            TInt32 diff = iNotes[i].iTimeMs - effectiveTimeMs;
            if (diff < 0)
                {
                diff = -diff;
                }
            if (diff <= 140 && diff < bestDiff)
                {
                bestDiff = diff;
                bestIndex = i;
                }
            }
        }

    if (bestIndex >= 0)
        {
        iNotes[bestIndex].iHit = ETrue;
        if (iNotes[bestIndex].iDurationMs > 0)
            {
            iNotes[bestIndex].iHolding = ETrue;
            }

        iCombo++;
        if (iCombo > iMaxCombo)
            {
            iMaxCombo = iCombo;
            }
        TInt multiplier = ComboMultiplier();

        if (bestDiff <= 70)
            {
            iScore += 100 * multiplier;
            iPerfectCount++;
            if (!iStarActive)
                {
                iStarEnergy += 5;
                if (iStarEnergy > 100)
                    {
                    iStarEnergy = 100;
                    }
                }
            iHitFlash[aLane] = 6;
            iFeedbackText.Copy(_L("PERFECT!"));
            iFeedbackColor = KRgbGreen;
            iFeedbackTimer = 15;
            }
        else
            {
            iScore += 50 * multiplier;
            iGoodCount++;
            if (!iStarActive)
                {
                iStarEnergy += 2;
                if (iStarEnergy > 100)
                    {
                    iStarEnergy = 100;
                    }
                }
            iHitFlash[aLane] = 4;
            iFeedbackText.Copy(_L("GOOD!"));
            iFeedbackColor = TRgb(0, 220, 255);
            iFeedbackTimer = 15;
            }
        }
    else
        {
        iCombo = 0;
        iMissCount++;
        TriggerVibrate(60);
        iFeedbackText.Copy(_L("MISS"));
        iFeedbackColor = KRgbRed;
        iFeedbackTimer = 15;
        }
    }

TRgb CMyGameView::LaneColor(TInt aLane) const
    {
    switch (aLane)
        {
        case 0:  return KRgbGreen;
        case 1:  return KRgbRed;
        case 2:  return KRgbYellow;
        default: return KRgbBlue;
        }
    }

void CMyGameView::DrawGame()
    {
    if (!iBackGc)
        {
        return;
        }

    // 1. Clear full screen with black
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(KRgbBlack);
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->DrawRect(TRect(0, 0, KScreenWidth, KScreenHeight));

    // 2. Fretboard background (X = 16..160)
    iBackGc->SetBrushColor(iStarActive ? TRgb(15, 45, 75) : TRgb(25, 25, 35));
    iBackGc->DrawRect(TRect(KFretLeft, KHudHeight, KFretLeft + KFretWidth, KScreenHeight));

    // 2b. Star Power vertical meter on left (X = 3..12, Y = 30..175)
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    if (iStarActive)
        {
        iBackGc->SetPenColor(KRgbWhite);
        }
    else if (iStarEnergy >= 50)
        {
        iBackGc->SetPenColor(KRgbYellow);
        }
    else
        {
        iBackGc->SetPenColor(TRgb(80, 90, 110));
        }
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(TRgb(15, 20, 30));
    iBackGc->DrawRect(TRect(3, 30, 12, 175));

    if (iStarEnergy > 0)
        {
        TInt fillH = (143 * iStarEnergy) / 100;
        if (fillH < 1)
            {
            fillH = 1;
            }
        iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
        iBackGc->SetBrushColor(TRgb(0, 220, 255));
        iBackGc->DrawRect(TRect(4, 174 - fillH, 11, 174));
        }

    // 3. Lane separator lines
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(iStarActive ? TRgb(0, 200, 255) : TRgb(70, 70, 90));
    for (TInt l = 0; l <= 4; l++)
        {
        TInt x = KFretLeft + l * KLaneWidth;
        if (x >= KFretLeft + KFretWidth)
            {
            x = KFretLeft + KFretWidth - 1;
            }
        iBackGc->DrawLine(TPoint(x, KHudHeight), TPoint(x, KScreenHeight));
        }

    // 4. Hit zone receptors at Y = 175 (28x14 px centered in each lane)
    for (TInt lane = 0; lane < 4; lane++)
        {
        TInt centerX = KFretLeft + lane * KLaneWidth + KLaneWidth / 2;
        TRect receptor(centerX - 14, KHitZoneY - 7, centerX + 14, KHitZoneY + 7);
        TRgb laneCol = LaneColor(lane);

        if (iHitFlash[lane] > 0)
            {
            TRect flashOuter(centerX - 17, KHitZoneY - 10, centerX + 17, KHitZoneY + 10);
            TRect flashInner(centerX - 15, KHitZoneY - 8, centerX + 15, KHitZoneY + 8);
            iBackGc->SetPenColor(KRgbWhite);
            iBackGc->SetBrushStyle(CGraphicsContext::ENullBrush);
            iBackGc->DrawRect(flashOuter);
            iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
            iBackGc->SetBrushColor(laneCol);
            iBackGc->DrawRect(flashInner);
            }
        else if (iLanePressed[lane])
            {
            iBackGc->SetPenColor(KRgbWhite);
            iBackGc->SetBrushColor(laneCol);
            iBackGc->DrawRect(receptor);
            }
        else
            {
            iBackGc->SetPenColor(laneCol);
            iBackGc->SetBrushColor(TRgb(15, 15, 22));
            iBackGc->DrawRect(receptor);
            }
        }

    // 5. Sustain tails (10 px wide)
    TInt32 effectiveTimeMs = iSongTimeMs - iAudioOffsetMs;
    for (TInt s = 0; s < iNoteCount; s++)
        {
        if (iNotes[s].iDurationMs > 0 && !iNotes[s].iHoldFinished)
            {
            TInt32 deltaHead = iNotes[s].iTimeMs - effectiveTimeMs;
            TInt yHead = KHitZoneY - static_cast<TInt>((deltaHead * 155) / 1500);
            TInt32 deltaEnd = (iNotes[s].iTimeMs + iNotes[s].iDurationMs) - effectiveTimeMs;
            TInt yEnd = KHitZoneY - static_cast<TInt>((deltaEnd * 155) / 1500);

            TInt topY = (yEnd < KHudHeight) ? KHudHeight : yEnd;
            TInt botY = iNotes[s].iHolding ? KHitZoneY : yHead;
            if (botY > KScreenHeight)
                {
                botY = KScreenHeight;
                }

            if (topY < botY && botY >= KHudHeight && topY <= KScreenHeight)
                {
                TInt centerX = KFretLeft + iNotes[s].iLane * KLaneWidth + KLaneWidth / 2;
                TRect tailRect(centerX - 5, topY, centerX + 5, botY);
                iBackGc->SetPenColor(KRgbWhite);
                iBackGc->SetBrushColor(iNotes[s].iHolding ? KRgbWhite : LaneColor(iNotes[s].iLane));
                iBackGc->DrawRect(tailRect);
                }
            }
        }

    // 6. Falling note heads (28x12 px with white outline)
    for (TInt i = 0; i < iNoteCount; i++)
        {
        if (iNotes[i].iHit)
            {
            continue;
            }

        TInt32 deltaMs = iNotes[i].iTimeMs - effectiveTimeMs;
        TInt y = KHitZoneY - static_cast<TInt>((deltaMs * 155) / 1500);
        if (y < 15 || y > KScreenHeight)
            {
            continue;
            }

        TInt centerX = KFretLeft + iNotes[i].iLane * KLaneWidth + KLaneWidth / 2;
        TRect noteRect(centerX - 14, y - 6, centerX + 14, y + 6);

        iBackGc->SetPenColor(iStarActive ? TRgb(0, 220, 255) : KRgbWhite);
        iBackGc->SetBrushColor(LaneColor(iNotes[i].iLane));
        iBackGc->DrawRect(noteRect);
        }

    // 6. Top HUD (Y = 0..18)
    const CFont* font = iEikonEnv->DenseFont();
    iBackGc->UseFont(font);
    iBackGc->SetPenColor(KRgbWhite);

    TBuf<32> scoreBuf;
    scoreBuf.Format(_L("SCORE:%d"), iScore);
    iBackGc->DrawText(scoreBuf, TPoint(2, 13));

    if (iAudioStatus.Length() > 0)
        {
        TInt scoreWidth = font->TextWidthInPixels(scoreBuf);
        iBackGc->SetPenColor(TRgb(180, 180, 200));
        iBackGc->DrawText(iAudioStatus, TPoint(2 + scoreWidth + 4, 13));
        }

    TBuf<32> rightBuf;
    rightBuf.Format(_L("x%d (%dX)"), iCombo, ComboMultiplier());
    TInt rightWidth = font->TextWidthInPixels(rightBuf);
    iBackGc->SetPenColor(KRgbYellow);
    iBackGc->DrawText(rightBuf, TPoint(KScreenWidth - rightWidth - 2, 13));

    if (iFeedbackTimer > 0 && iFeedbackText.Length() > 0)
        {
        TInt fbWidth = font->TextWidthInPixels(iFeedbackText);
        iBackGc->SetPenColor(iFeedbackColor);
        iBackGc->DrawText(iFeedbackText, TPoint((KScreenWidth - fbWidth) / 2, 148));
        }

    iBackGc->DiscardFont();
    }

void CMyGameView::DrawCurrentState()
    {
    if (!iBackGc)
        {
        return;
        }

    switch (iState)
        {
        case EStateSplash:
            DrawSplash();
            break;
        case EStateSongSelect:
            DrawSongSelect();
            break;
        case EStateKeyConfig:
            DrawKeyConfig();
            break;
        case EStateAbout:
            DrawAbout();
            break;
        case EStatePaused:
            DrawGame();
            DrawPause();
            break;
        case EStateResults:
            DrawGame();
            DrawResults();
            break;
        case EStateAudioOffset:
            if (iPrevState == EStateSongSelect)
                {
                DrawSongSelect();
                }
            else if (iPrevState == EStatePaused)
                {
                DrawGame();
                DrawPause();
                }
            else if (iPrevState == EStateResults)
                {
                DrawGame();
                DrawResults();
                }
            else
                {
                DrawGame();
                }
            DrawAudioOffset();
            break;
        default:
            DrawGame();
            break;
        }

    if (iVolumeBannerTimer > 0)
        {
        DrawVolumeBanner();
        }
    }

TRgb CMyGameView::FadeColor(TRgb aColor, TInt aAlpha) const
    {
    if (aAlpha <= 0)
        {
        return KRgbBlack;
        }
    if (aAlpha >= 255)
        {
        return aColor;
        }
    return TRgb((aColor.Red() * aAlpha) >> 8,
                (aColor.Green() * aAlpha) >> 8,
                (aColor.Blue() * aAlpha) >> 8);
    }

void CMyGameView::DrawSplash()
    {
    if (iSplashStage == 0)
        {
        // Screen 0: Pure black background with N-GAGE / S60 emblem
        iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
        iBackGc->SetBrushColor(KRgbBlack);
        iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
        iBackGc->DrawRect(TRect(0, 0, KScreenWidth, KScreenHeight));

        // Decorative N-Gage style frame & accent lines
        iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
        iBackGc->SetPenColor(FadeColor(TRgb(0, 190, 255), iSplashAlpha));
        iBackGc->DrawLine(TPoint(24, 72), TPoint(KScreenWidth - 24, 72));
        iBackGc->SetPenColor(FadeColor(TRgb(220, 30, 50), iSplashAlpha));
        iBackGc->DrawLine(TPoint(36, 126), TPoint(KScreenWidth - 36, 126));

        const CFont* titleFont = iEikonEnv->TitleFont();
        iBackGc->UseFont(titleFont);
        TBuf<32> ngageTxt(_L("N-GAGE / S60"));
        TInt nw = titleFont->TextWidthInPixels(ngageTxt);
        iBackGc->SetPenColor(FadeColor(KRgbWhite, iSplashAlpha));
        iBackGc->DrawText(ngageTxt, TPoint((KScreenWidth - nw) / 2, 100));
        iBackGc->DiscardFont();

        const CFont* denseFont = iEikonEnv->DenseFont();
        iBackGc->UseFont(denseFont);
        TBuf<32> subTxt(_L("HOMEBREW RHYTHM ENGINE"));
        TInt sw = denseFont->TextWidthInPixels(subTxt);
        iBackGc->SetPenColor(FadeColor(TRgb(150, 210, 255), iSplashAlpha));
        iBackGc->DrawText(subTxt, TPoint((KScreenWidth - sw) / 2, 118));
        iBackGc->DiscardFont();
        return;
        }

    // Screen 1: Title Logo (MUSIC SESSION)
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(FadeColor(TRgb(18, 12, 22), iSplashAlpha));
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->DrawRect(TRect(0, 0, KScreenWidth, KScreenHeight));

    // Background guitar strings & frets
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(FadeColor(TRgb(38, 32, 48), iSplashAlpha));
    for (TInt fy = 24; fy <= 184; fy += 32)
        {
        iBackGc->DrawLine(TPoint(0, fy), TPoint(KScreenWidth, fy));
        }
    iBackGc->SetPenColor(FadeColor(TRgb(55, 45, 70), iSplashAlpha));
    for (TInt sx = 28; sx <= 148; sx += 24)
        {
        iBackGc->DrawLine(TPoint(sx, 0), TPoint(sx, KScreenHeight));
        }

    // Vector shield / guitar pick emblem (X = 38..138, Y = 30..115)
    TPoint shieldPts[5];
    shieldPts[0] = TPoint(42, 30);
    shieldPts[1] = TPoint(134, 30);
    shieldPts[2] = TPoint(138, 74);
    shieldPts[3] = TPoint(88, 115);
    shieldPts[4] = TPoint(38, 74);

    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(FadeColor(TRgb(28, 20, 38), iSplashAlpha));
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(FadeColor(TRgb(235, 30, 45), iSplashAlpha));
    iBackGc->DrawPolygon(shieldPts, 5);

    // Inner bright rim highlight
    TPoint innerPts[5];
    innerPts[0] = TPoint(45, 33);
    innerPts[1] = TPoint(131, 33);
    innerPts[2] = TPoint(134, 73);
    innerPts[3] = TPoint(88, 111);
    innerPts[4] = TPoint(42, 73);
    iBackGc->SetBrushStyle(CGraphicsContext::ENullBrush);
    iBackGc->SetPenColor(FadeColor(TRgb(255, 110, 90), iSplashAlpha));
    iBackGc->DrawPolygon(innerPts, 5);

    // 4 colored vertical bars/notes inside the shield (Green, Red, Yellow, Blue)
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    for (TInt lane = 0; lane < 4; lane++)
        {
        TInt bx = 56 + lane * 17;
        TInt bTop = 42 + ((lane == 0 || lane == 3) ? 4 : 0);
        TInt bBot = (lane == 1 || lane == 2) ? 94 : 84;
        TRgb col = FadeColor(LaneColor(lane), iSplashAlpha);
        iBackGc->SetBrushColor(col);
        iBackGc->DrawRect(TRect(bx, bTop, bx + 11, bBot));

        // Note highlight bar near bottom of each strip
        iBackGc->SetBrushColor(FadeColor(KRgbWhite, iSplashAlpha));
        iBackGc->DrawRect(TRect(bx + 1, bBot - 7, bx + 10, bBot - 3));
        }

    // Title "MUSIC SESSION" with drop shadow
    const CFont* titleFont = iEikonEnv->TitleFont();
    iBackGc->UseFont(titleFont);
    TBuf<24> mainTitle(_L("MUSIC SESSION"));
    TInt mtw = titleFont->TextWidthInPixels(mainTitle);
    TInt mtx = (KScreenWidth - mtw) / 2;
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(FadeColor(TRgb(120, 10, 20), iSplashAlpha));
    iBackGc->DrawText(mainTitle, TPoint(mtx + 1, 138));
    iBackGc->SetPenColor(FadeColor(KRgbWhite, iSplashAlpha));
    iBackGc->DrawText(mainTitle, TPoint(mtx, 136));
    iBackGc->DiscardFont();

    // Subtitle "PORTABLE EDITION"
    const CFont* denseFont = iEikonEnv->DenseFont();
    iBackGc->UseFont(denseFont);
    TBuf<24> subTitle(_L("PORTABLE EDITION"));
    TInt stw = denseFont->TextWidthInPixels(subTitle);
    iBackGc->SetPenColor(FadeColor(TRgb(255, 200, 60), iSplashAlpha));
    iBackGc->DrawText(subTitle, TPoint((KScreenWidth - stw) / 2, 154));

    // Smoothly blinking "PRESS 5 TO START" at Y = 175
    TInt phase = iSplashTimer % 30;
    TInt blinkAlpha = (phase < 15) ? (80 + phase * 12) : (255 - (phase - 15) * 12);
    if (blinkAlpha > 255)
        {
        blinkAlpha = 255;
        }
    TInt combinedAlpha = (blinkAlpha * iSplashAlpha) >> 8;

    TBuf<24> pressTxt(_L("PRESS 5 TO START"));
    TInt ptw = denseFont->TextWidthInPixels(pressTxt);
    iBackGc->SetPenColor(FadeColor(KRgbWhite, combinedAlpha));
    iBackGc->DrawText(pressTxt, TPoint((KScreenWidth - ptw) / 2, 175));

    iBackGc->DiscardFont();
    }


void CMyGameView::DrawSongSelect()
    {
    // 1. Deep dark burgundy/graphite background
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(TRgb(18, 12, 22));
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->DrawRect(TRect(0, 0, KScreenWidth, KScreenHeight));

    // Stylized guitar neck texture (X = 20..156, Y = 24..136)
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(TRgb(45, 40, 55));
    for (TInt fy = 36; fy <= 116; fy += 20)
        {
        iBackGc->DrawLine(TPoint(20, fy), TPoint(156, fy));
        }
    iBackGc->SetPenColor(TRgb(55, 55, 70));
    for (TInt sx = 28; sx <= 148; sx += 24)
        {
        iBackGc->DrawLine(TPoint(sx, 24), TPoint(sx, 136));
        }

    // Top header (Y = 0..24)
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->SetBrushColor(TRgb(130, 15, 25));
    iBackGc->DrawRect(TRect(0, 0, KScreenWidth, 24));
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(KRgbRed);
    iBackGc->DrawLine(TPoint(0, 23), TPoint(KScreenWidth, 23));

    const CFont* font = iEikonEnv->DenseFont();
    iBackGc->UseFont(font);

    TBuf<32> title(_L("MUSIC SESSION"));
    TInt tw = font->TextWidthInPixels(title);
    iBackGc->SetPenColor(KRgbWhite);
    iBackGc->DrawText(title, TPoint((KScreenWidth - tw) / 2, 17));

    // 2. Song list (Y = 26..134, 5 visible rows)
    const TInt visibleCount = 5;
    for (TInt idx = 0; idx < visibleCount; idx++)
        {
        TInt songIdx = iSongScroll + idx;
        if (songIdx >= iSongCount)
            {
            break;
            }
        TInt yTop = 27 + idx * 21;
        TBuf<36> itemName;
        if (songIdx == iSelectedSong)
            {
            TRect rowRect(6, yTop, KScreenWidth - 6, yTop + 19);
            iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
            iBackGc->SetPenColor(KRgbWhite);
            iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
            iBackGc->SetBrushColor(TRgb(45, 35, 65));
            iBackGc->DrawRect(rowRect);

            iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
            iBackGc->SetBrushColor(LaneColor(songIdx % 4));
            iBackGc->DrawRect(TRect(7, yTop + 1, 11, yTop + 18));

            itemName.Copy(_L("> "));
            itemName.Append(iSongNames[songIdx].Left(22));
            iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
            iBackGc->SetPenColor(KRgbYellow);
            iBackGc->DrawText(itemName, TPoint(14, yTop + 14));
            }
        else
            {
            itemName.Copy(iSongNames[songIdx].Left(24));
            iBackGc->SetPenColor(TRgb(200, 200, 210));
            iBackGc->DrawText(itemName, TPoint(12, yTop + 14));
            }
        }

    // 3. Bottom amp panel (Y = 132..208)
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(TRgb(15, 15, 20));
    iBackGc->DrawRect(TRect(0, 132, KScreenWidth, KScreenHeight));

    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(KRgbRed);
    iBackGc->DrawLine(TPoint(0, 132), TPoint(KScreenWidth, 132));
    iBackGc->SetPenColor(TRgb(80, 80, 100));
    iBackGc->DrawLine(TPoint(0, 133), TPoint(KScreenWidth, 133));

    // 4 card borders + bottom audio mode bar
    iBackGc->SetPenColor(TRgb(60, 60, 80));
    iBackGc->SetBrushColor(TRgb(20, 20, 28));
    iBackGc->DrawRect(TRect(2, 135, 86, 162));
    iBackGc->DrawRect(TRect(90, 135, 174, 162));
    iBackGc->DrawRect(TRect(2, 164, 86, 193));
    iBackGc->DrawRect(TRect(90, 164, 174, 193));
    iBackGc->DrawRect(TRect(2, 195, 174, 207));

    // Top-left: DIFFICULTY
    TBuf<24> lbl(_L("DIFFICULTY"));
    TInt lw = font->TextWidthInPixels(lbl);
    iBackGc->SetPenColor(TRgb(140, 140, 160));
    iBackGc->DrawText(lbl, TPoint(44 - lw / 2, 145));

    TBuf<24> diffStr;
    TRgb diffCol = KRgbYellow;
    switch (iDifficulty)
        {
        case EDiffEasy:   diffStr.Copy(_L("< EASY >"));   diffCol = KRgbGreen; break;
        case EDiffMedium: diffStr.Copy(_L("< MEDIUM >")); diffCol = KRgbYellow; break;
        case EDiffHard:   diffStr.Copy(_L("< HARD >"));   diffCol = TRgb(255, 140, 0); break;
        default:          diffStr.Copy(_L("< EXPERT >")); diffCol = KRgbRed; break;
        }
    TInt dw = font->TextWidthInPixels(diffStr);
    iBackGc->SetPenColor(diffCol);
    iBackGc->DrawText(diffStr, TPoint(44 - dw / 2, 159));

    // Top-right: HIGHSCORE
    lbl.Copy(_L("HIGHSCORE"));
    lw = font->TextWidthInPixels(lbl);
    iBackGc->SetPenColor(TRgb(140, 140, 160));
    iBackGc->DrawText(lbl, TPoint(132 - lw / 2, 145));

    TBuf<24> bestStr;
    if (iBestScores[iDifficulty] > 0)
        {
        bestStr.Format(_L("%d [%c]"), iBestScores[iDifficulty], static_cast<TUint>(iBestRanks[iDifficulty]));
        iBackGc->SetPenColor(KRgbYellow);
        }
    else
        {
        bestStr.Copy(_L("---"));
        iBackGc->SetPenColor(KRgbWhite);
        }
    TInt bw = font->TextWidthInPixels(bestStr);
    iBackGc->DrawText(bestStr, TPoint(132 - bw / 2, 159));

    // Bottom-left: OFFSET
    lbl.Copy(_L("OFFSET [1/3]"));
    lw = font->TextWidthInPixels(lbl);
    iBackGc->SetPenColor(TRgb(140, 140, 160));
    iBackGc->DrawText(lbl, TPoint(44 - lw / 2, 174));

    TBuf<24> offStr;
    if (iAudioOffsetMs >= 0)
        {
        offStr.Format(_L("+%d ms"), iAudioOffsetMs);
        }
    else
        {
        offStr.Format(_L("%d ms"), iAudioOffsetMs);
        }
    TInt ow = font->TextWidthInPixels(offStr);
    iBackGc->SetPenColor(TRgb(100, 220, 255));
    iBackGc->DrawText(offStr, TPoint(44 - ow / 2, 188));

    // Bottom-right: VOLUME equalizer (10 vertical bars)
    lbl.Copy(_L("VOL [* / #]"));
    lw = font->TextWidthInPixels(lbl);
    iBackGc->SetPenColor(TRgb(140, 140, 160));
    iBackGc->DrawText(lbl, TPoint(132 - lw / 2, 174));

    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    for (TInt b = 0; b < 10; b++)
        {
        TInt bx = 98 + b * 7;
        TInt bh = 6 + (b / 2);
        TInt by = 190 - bh;
        if (b < iVolumeLevel)
            {
            if (b < 4)
                {
                iBackGc->SetBrushColor(KRgbGreen);
                }
            else if (b < 7)
                {
                iBackGc->SetBrushColor(KRgbYellow);
                }
            else
                {
                iBackGc->SetBrushColor(KRgbRed);
                }
            }
        else
            {
            iBackGc->SetBrushColor(TRgb(45, 45, 55));
            }
        iBackGc->DrawRect(TRect(bx, by, bx + 5, 190));
        }

    // Bottom bar: AUDIO priority ([0] AUDIO: WAV / AUDIO: MIDI)
    TBuf<24> audioModeStr;
    if (iPreferMidi)
        {
        audioModeStr.Copy(_L("AUDIO: MIDI [0]"));
        iBackGc->SetPenColor(TRgb(120, 255, 160));
        }
    else
        {
        audioModeStr.Copy(_L("AUDIO: WAV [0]"));
        iBackGc->SetPenColor(TRgb(100, 220, 255));
        }
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    TInt amw = font->TextWidthInPixels(audioModeStr);
    iBackGc->DrawText(audioModeStr, TPoint((KScreenWidth - amw) / 2, 205));

    iBackGc->DiscardFont();
    }

void CMyGameView::DrawVolumeBanner()
    {
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(TRgb(20, 20, 35));
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(KRgbYellow);
    iBackGc->DrawRect(TRect(24, 86, KScreenWidth - 24, 118));

    const CFont* font = iEikonEnv->DenseFont();
    iBackGc->UseFont(font);
    TBuf<24> volBuf;
    volBuf.Format(_L("VOLUME: %d / 10"), iVolumeLevel);
    TInt vw = font->TextWidthInPixels(volBuf);
    iBackGc->SetPenColor(KRgbWhite);
    iBackGc->DrawText(volBuf, TPoint((KScreenWidth - vw) / 2, 106));
    iBackGc->DiscardFont();
    }

void CMyGameView::DrawAudioOffset()
    {
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(TRgb(15, 15, 28));
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(TRgb(100, 220, 255));
    iBackGc->DrawRect(TRect(12, 62, KScreenWidth - 12, 146));

    const CFont* font = iEikonEnv->DenseFont();
    iBackGc->UseFont(font);

    TBuf<32> title(_L("AUDIO OFFSET"));
    TInt tw = font->TextWidthInPixels(title);
    iBackGc->SetPenColor(KRgbYellow);
    iBackGc->DrawText(title, TPoint((KScreenWidth - tw) / 2, 80));

    TBuf<24> valStr;
    if (iAudioOffsetMs >= 0)
        {
        valStr.Format(_L("+%d ms"), iAudioOffsetMs);
        }
    else
        {
        valStr.Format(_L("%d ms"), iAudioOffsetMs);
        }
    TInt vw = font->TextWidthInPixels(valStr);
    iBackGc->SetPenColor(KRgbWhite);
    iBackGc->DrawText(valStr, TPoint((KScreenWidth - vw) / 2, 98));

    // Horizontal scale from -300 to +300 ms (120 px wide: X = 28..148, center = 88)
    const TInt barLeft = 28;
    const TInt barRight = 148;
    const TInt barCenter = 88;
    const TInt barTop = 108;
    const TInt barBottom = 116;

    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(TRgb(100, 100, 130));
    iBackGc->SetBrushColor(TRgb(35, 35, 50));
    iBackGc->DrawRect(TRect(barLeft, barTop, barRight, barBottom));

    // Center mark (0 ms)
    iBackGc->SetPenColor(KRgbWhite);
    iBackGc->DrawLine(TPoint(barCenter, barTop - 3), TPoint(barCenter, barBottom + 3));

    // Current offset fill and marker
    TInt curX = barCenter + (iAudioOffsetMs * 60) / 300;
    if (curX < barLeft)
        {
        curX = barLeft;
        }
    if (curX > barRight)
        {
        curX = barRight;
        }

    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->SetBrushColor(TRgb(0, 180, 255));
    if (curX > barCenter)
        {
        iBackGc->DrawRect(TRect(barCenter + 1, barTop + 1, curX, barBottom - 1));
        }
    else if (curX < barCenter)
        {
        iBackGc->DrawRect(TRect(curX, barTop + 1, barCenter, barBottom - 1));
        }

    iBackGc->SetBrushColor(KRgbYellow);
    iBackGc->DrawRect(TRect(curX - 2, barTop - 2, curX + 2, barBottom + 2));

    TBuf<32> hint(_L("Left/Right: +-10ms | 5: OK"));
    TInt hw = font->TextWidthInPixels(hint);
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(TRgb(180, 180, 200));
    iBackGc->DrawText(hint, TPoint((KScreenWidth - hw) / 2, 136));

    iBackGc->DiscardFont();
    }

void CMyGameView::DrawPause()
    {
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(TRgb(15, 15, 25));
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(KRgbWhite);
    iBackGc->DrawRect(TRect(22, 48, KScreenWidth - 22, 160));

    const CFont* font = iEikonEnv->DenseFont();
    iBackGc->UseFont(font);

    TBuf<16> title(_L("PAUSED"));
    TInt tw = font->TextWidthInPixels(title);
    iBackGc->SetPenColor(KRgbYellow);
    iBackGc->DrawText(title, TPoint((KScreenWidth - tw) / 2, 70));

    for (TInt i = 0; i < 3; i++)
        {
        TBuf<16> label;
        if (i == 0)
            {
            label.Copy(_L("Resume"));
            }
        else if (i == 1)
            {
            label.Copy(_L("Restart"));
            }
        else
            {
            label.Copy(_L("Song Select"));
            }

        TInt yTop = 82 + i * 22;
        TRect row(32, yTop, KScreenWidth - 32, yTop + 18);
        if (i == iPauseSelection)
            {
            iBackGc->SetPenColor(KRgbWhite);
            iBackGc->SetBrushColor(TRgb(40, 70, 120));
            iBackGc->DrawRect(row);
            iBackGc->SetPenColor(KRgbWhite);
            }
        else
            {
            iBackGc->SetPenColor(TRgb(25, 25, 38));
            iBackGc->SetBrushColor(TRgb(20, 20, 30));
            iBackGc->DrawRect(row);
            iBackGc->SetPenColor(TRgb(180, 180, 200));
            }
        TInt lw = font->TextWidthInPixels(label);
        iBackGc->DrawText(label, TPoint((KScreenWidth - lw) / 2, yTop + 13));
        }

    iBackGc->DiscardFont();
    }

TChar CMyGameView::ComputeRank(TInt& aAccuracyOut) const
    {
    TInt total = iPerfectCount + iGoodCount + iMissCount;
    aAccuracyOut = (total > 0) ? ((iPerfectCount * 100 + iGoodCount * 50) / total) : 100;
    if (aAccuracyOut >= 95)
        {
        return 'S';
        }
    if (aAccuracyOut >= 85)
        {
        return 'A';
        }
    if (aAccuracyOut >= 70)
        {
        return 'B';
        }
    return 'C';
    }

void CMyGameView::CheckHighScore()
    {
    if (iDifficulty < 0 || iDifficulty >= 4)
        {
        return;
        }
    TInt acc = 0;
    TChar rank = ComputeRank(acc);
    if (iScore > iBestScores[iDifficulty])
        {
        iBestScores[iDifficulty] = iScore;
        iBestRanks[iDifficulty] = rank;
        iNewHighScore = ETrue;
        SaveSongScores();
        }
    }

void CMyGameView::DrawResults()
    {
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(TRgb(15, 15, 25));
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(KRgbWhite);
    iBackGc->DrawRect(TRect(8, 20, KScreenWidth - 8, KScreenHeight - 14));

    const CFont* font = iEikonEnv->DenseFont();
    iBackGc->UseFont(font);

    TBuf<32> line;
    line.Copy(_L("TRACK COMPLETE!"));
    TInt w = font->TextWidthInPixels(line);
    iBackGc->SetPenColor(KRgbYellow);
    iBackGc->DrawText(line, TPoint((KScreenWidth - w) / 2, 40));

    if (iNewHighScore)
        {
        line.Copy(_L("NEW HIGH SCORE!"));
        w = font->TextWidthInPixels(line);
        iBackGc->SetPenColor(KRgbGreen);
        iBackGc->DrawText(line, TPoint((KScreenWidth - w) / 2, 56));
        }

    iBackGc->SetPenColor(KRgbWhite);
    line.Format(_L("SCORE: %d"), iScore);
    w = font->TextWidthInPixels(line);
    iBackGc->DrawText(line, TPoint((KScreenWidth - w) / 2, 74));

    line.Format(_L("MAX COMBO: %d"), iMaxCombo);
    w = font->TextWidthInPixels(line);
    iBackGc->DrawText(line, TPoint((KScreenWidth - w) / 2, 92));

    line.Format(_L("P:%d  G:%d  M:%d"), iPerfectCount, iGoodCount, iMissCount);
    w = font->TextWidthInPixels(line);
    iBackGc->SetPenColor(TRgb(180, 220, 255));
    iBackGc->DrawText(line, TPoint((KScreenWidth - w) / 2, 112));

    TInt acc = 0;
    TChar rankChar = ComputeRank(acc);
    TRgb rankCol = KRgbRed;
    if (rankChar == 'S')
        {
        rankCol = KRgbYellow;
        }
    else if (rankChar == 'A')
        {
        rankCol = KRgbGreen;
        }
    else if (rankChar == 'B')
        {
        rankCol = TRgb(0, 220, 255);
        }

    line.Format(_L("ACC: %d%%  RANK: %c"), acc, static_cast<TUint>(rankChar));
    w = font->TextWidthInPixels(line);
    iBackGc->SetPenColor(rankCol);
    iBackGc->DrawText(line, TPoint((KScreenWidth - w) / 2, 134));

    line.Copy(_L("Press 5 to Retry"));
    w = font->TextWidthInPixels(line);
    iBackGc->SetPenColor(KRgbWhite);
    iBackGc->DrawText(line, TPoint((KScreenWidth - w) / 2, 166));

    line.Copy(_L("Press 7 to Select Song"));
    w = font->TextWidthInPixels(line);
    iBackGc->SetPenColor(TRgb(180, 220, 255));
    iBackGc->DrawText(line, TPoint((KScreenWidth - w) / 2, 181));

    iBackGc->DiscardFont();
    }

void CMyGameView::DrawKeyConfig()
    {
    if (!iBackGc)
        {
        return;
        }

    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(KRgbBlack);
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->DrawRect(TRect(0, 0, KScreenWidth, KScreenHeight));

    TRgb laneCol = LaneColor(iConfigStep);
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(laneCol);
    iBackGc->SetBrushColor(TRgb(25, 25, 35));
    iBackGc->DrawRect(TRect(10, 64, KScreenWidth - 10, 144));

    const CFont* font = iEikonEnv->DenseFont();
    iBackGc->UseFont(font);
    iBackGc->SetPenColor(KRgbWhite);

    TBuf<32> line1(_L("Press key for"));
    TBuf<32> line2;
    switch (iConfigStep)
        {
        case 0:  line2.Copy(_L("Lane 1 (Green)"));  break;
        case 1:  line2.Copy(_L("Lane 2 (Red)"));    break;
        case 2:  line2.Copy(_L("Lane 3 (Yellow)")); break;
        default: line2.Copy(_L("Lane 4 (Blue)"));   break;
        }

    TInt w1 = font->TextWidthInPixels(line1);
    TInt w2 = font->TextWidthInPixels(line2);
    iBackGc->DrawText(line1, TPoint((KScreenWidth - w1) / 2, 96));
    iBackGc->SetPenColor(laneCol);
    iBackGc->DrawText(line2, TPoint((KScreenWidth - w2) / 2, 118));

    iBackGc->DiscardFont();
    }

void CMyGameView::DrawAbout()
    {
    if (!iBackGc)
        {
        return;
        }

    // 1. Dark burgundy/graphite background
    iBackGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iBackGc->SetBrushColor(TRgb(18, 12, 22));
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->DrawRect(TRect(0, 0, KScreenWidth, KScreenHeight));

    // Subtle fretboard strings in background
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(TRgb(38, 34, 48));
    for (TInt sx = 28; sx <= 148; sx += 24)
        {
        iBackGc->DrawLine(TPoint(sx, 22), TPoint(sx, 190));
        }

    // 2. Scarlet top header (Y = 0..22)
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->SetBrushColor(TRgb(130, 15, 25));
    iBackGc->DrawRect(TRect(0, 0, KScreenWidth, 22));
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(KRgbRed);
    iBackGc->DrawLine(TPoint(0, 21), TPoint(KScreenWidth, 21));

    const CFont* font = iEikonEnv->DenseFont();
    iBackGc->UseFont(font);

    TBuf<16> title(_L("ABOUT"));
    TInt tw = font->TextWidthInPixels(title);
    iBackGc->SetPenColor(KRgbWhite);
    iBackGc->DrawText(title, TPoint((KScreenWidth - tw) / 2, 16));

    // 3. About text lines (25 lines, 11 visible at 14px step)
    const TInt KTotalLines = 25;
    const TInt KVisibleLines = 11;
    const TInt KLineStep = 14;
    const TInt KStartY = 38;

    const TText* const lines[KTotalLines] =
        {
        _S("Music Session v1.0"),
        _S("Portable rhythm game"),
        _S("for Symbian S60."),
        _S(""),
        _S("[HOW TO PLAY]"),
        _S("Hit falling notes on"),
        _S("the bottom line to"),
        _S("build your combo."),
        _S("Hold long notes for"),
        _S("extra sustain pts!"),
        _S(""),
        _S("[STAR POWER]"),
        _S("Fill the blue bar to"),
        _S("50%+ and press Fire"),
        _S("or 0 for 2X score!"),
        _S(""),
        _S("[CUSTOM SONGS]"),
        _S("Put track.txt and"),
        _S("track.wav / .mid in:"),
        _S("E:\\MusicSession\\Songs"),
        _S(""),
        _S("[CREDITS]"),
        _S("Created with help of"),
        _S("Gemini AI & Cline"),
        _S("for Symbian S60.")
        };

    for (TInt i = 0; i < KVisibleLines; i++)
        {
        TInt idx = iAboutScrollOffset + i;
        if (idx >= KTotalLines)
            {
            break;
            }
        TPtrC linePtr(lines[idx]);
        if (linePtr.Length() == 0)
            {
            continue;
            }
        if (idx == 0)
            {
            iBackGc->SetPenColor(KRgbYellow);
            }
        else if (linePtr[0] == '[')
            {
            iBackGc->SetPenColor(TRgb(0, 220, 255));
            }
        else if (idx == 1 || idx == 2 || idx == 19)
            {
            iBackGc->SetPenColor(KRgbWhite);
            }
        else
            {
            iBackGc->SetPenColor(TRgb(200, 205, 215));
            }
        iBackGc->DrawText(linePtr, TPoint(8, KStartY + i * KLineStep));
        }

    // 4. Right scrollbar (X = 171..174, Y = 26..186)
    if (KTotalLines > KVisibleLines)
        {
        const TInt trackTop = 26;
        const TInt trackBot = 186;
        const TInt trackH = trackBot - trackTop;
        iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
        iBackGc->SetBrushColor(TRgb(35, 35, 48));
        iBackGc->DrawRect(TRect(171, trackTop, 174, trackBot));

        TInt thumbH = (trackH * KVisibleLines) / KTotalLines;
        if (thumbH < 12)
            {
            thumbH = 12;
            }
        TInt maxScroll = KTotalLines - KVisibleLines;
        TInt thumbY = trackTop + ((trackH - thumbH) * iAboutScrollOffset) / maxScroll;
        iBackGc->SetBrushColor(TRgb(0, 200, 255));
        iBackGc->DrawRect(TRect(171, thumbY, 174, thumbY + thumbH));
        }

    // 5. Bottom hint bar (Y = 190..208)
    iBackGc->SetPenStyle(CGraphicsContext::ENullPen);
    iBackGc->SetBrushColor(TRgb(15, 15, 20));
    iBackGc->DrawRect(TRect(0, 190, KScreenWidth, KScreenHeight));
    iBackGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iBackGc->SetPenColor(KRgbRed);
    iBackGc->DrawLine(TPoint(0, 190), TPoint(KScreenWidth, 190));

    TBuf<32> hint(_L("Up/Down: Scroll | C: Back"));
    TInt hw = font->TextWidthInPixels(hint);
    iBackGc->SetPenColor(TRgb(180, 185, 200));
    iBackGc->DrawText(hint, TPoint((KScreenWidth - hw) / 2, 204));

    iBackGc->DiscardFont();
    }

void CMyGameView::LoadSettings()
    {
    RFs fs;
    if (fs.Connect() != KErrNone)
        {
        return;
        }

    RFile file;
    if (file.Open(fs, KSettingsPath, EFileRead) == KErrNone)
        {
        TSettingsData data;
        TPtr8 ptr(reinterpret_cast<TUint8*>(&data), sizeof(data));
        if (file.Read(ptr) == KErrNone && ptr.Length() == sizeof(data))
            {
            for (TInt i = 0; i < 4; i++)
                {
                iKeyScanCodes[i] = data.iKeyScanCodes[i];
                }
            if (data.iVolumeLevel >= 0 && data.iVolumeLevel <= 10)
                {
                iVolumeLevel = data.iVolumeLevel;
                }
            if (data.iAudioOffsetMs >= -300 && data.iAudioOffsetMs <= 300)
                {
                iAudioOffsetMs = data.iAudioOffsetMs;
                }
            }
        file.Close();
        }
    fs.Close();
    }

void CMyGameView::SaveSettings()
    {
    RFs fs;
    if (fs.Connect() != KErrNone)
        {
        return;
        }

    fs.MkDirAll(KKeyConfigDir);

    TSettingsData data;
    for (TInt i = 0; i < 4; i++)
        {
        data.iKeyScanCodes[i] = iKeyScanCodes[i];
        }
    data.iVolumeLevel = iVolumeLevel;
    data.iAudioOffsetMs = iAudioOffsetMs;

    RFile file;
    if (file.Replace(fs, KSettingsPath, EFileWrite) == KErrNone)
        {
        TPtrC8 ptr(reinterpret_cast<const TUint8*>(&data), sizeof(data));
        file.Write(ptr);
        file.Close();
        }
    fs.Close();
    }

void CMyGameView::GetScoreFilePath(TFileName& aOutPath) const
    {
    if (iSelectedSong >= 0 && iSelectedSong < iSongCount && iSongPaths[iSelectedSong].Length() > 0)
        {
        aOutPath.Copy(iSongPaths[iSelectedSong]);
        aOutPath.Append(KScoreFileName);
        }
    else
        {
        aOutPath.Copy(KDemoScorePath);
        }
    }

void CMyGameView::LoadSongScores()
    {
    for (TInt i = 0; i < 4; i++)
        {
        iBestScores[i] = 0;
        iBestRanks[i] = '-';
        }

    TFileName path;
    GetScoreFilePath(path);

    RFs fs;
    if (fs.Connect() != KErrNone)
        {
        return;
        }

    RFile file;
    if (file.Open(fs, path, EFileRead) == KErrNone)
        {
        TSongScoreData data;
        TPtr8 ptr(reinterpret_cast<TUint8*>(&data), sizeof(data));
        if (file.Read(ptr) == KErrNone && ptr.Length() == sizeof(data))
            {
            for (TInt j = 0; j < 4; j++)
                {
                iBestScores[j] = data.iBestScores[j];
                iBestRanks[j] = TChar(data.iBestRanks[j]);
                }
            }
        file.Close();
        }
    fs.Close();
    }

void CMyGameView::SaveSongScores()
    {
    TFileName path;
    GetScoreFilePath(path);

    RFs fs;
    if (fs.Connect() != KErrNone)
        {
        return;
        }

    if (iSelectedSong < 0 || iSelectedSong >= iSongCount || iSongPaths[iSelectedSong].Length() == 0)
        {
        fs.MkDirAll(KKeyConfigDir);
        }

    TSongScoreData data;
    for (TInt i = 0; i < 4; i++)
        {
        data.iBestScores[i] = iBestScores[i];
        data.iBestRanks[i] = static_cast<TInt>(iBestRanks[i]);
        }

    RFile file;
    if (file.Replace(fs, path, EFileWrite) == KErrNone)
        {
        TPtrC8 ptr(reinterpret_cast<const TUint8*>(&data), sizeof(data));
        file.Write(ptr);
        file.Close();
        }
    fs.Close();
    }


