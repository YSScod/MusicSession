#ifndef __MYGAMEVIEW_H__
#define __MYGAMEVIEW_H__

#include <coecntrl.h>
#include <e32std.h>
#include <gdi.h>
#include <mdaaudiosampleplayer.h>
#include "MyGame.hrh"

class CFbsBitmap;
class CFbsBitmapDevice;
class CFbsBitGc;
class CVibraControl;

struct TNote
    {
    TInt32 iTimeMs;
    TInt32 iDurationMs;
    TInt iLane;
    TBool iHit;
    TBool iMissed;
    TBool iHolding;
    TBool iHoldFinished;
    };

enum TGameState
    {
    EStateSplash = 0,
    EStateSongSelect,
    EStatePlaying,
    EStatePaused,
    EStateResults,
    EStateKeyConfig,
    EStateAbout,
    EStateAudioOffset
    };

enum TDifficulty
    {
    EDiffEasy = 0,
    EDiffMedium,
    EDiffHard,
    EDiffExpert
    };

class CMyGameView : public CCoeControl, public MMdaAudioPlayerCallback
    {
public:
    enum
        {
        KMaxNotes = 1024,
        KMaxSongs = 32
        };

    static CMyGameView* NewL();
    static CMyGameView* NewLC();
    virtual ~CMyGameView();

    void ResetGame();
    void StartKeyConfig();
    void ShowSongSelect();
    void ShowAbout();
    void ShowAudioOffset();
    void CycleVolume();
    void TogglePause();
    void CycleAudioOffset();

public: // from CCoeControl
    void Draw(const TRect& aRect) const;
    TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType);

public: // from MMdaAudioPlayerCallback
    void MapcInitComplete(TInt aError, const TTimeIntervalMicroSeconds& aDuration);
    void MapcPlayComplete(TInt aError);

private:
    CMyGameView();
    void ConstructL();

    // Double buffering: off-screen bitmap 176x208
    CFbsBitmap* iBackBuffer;
    CFbsBitmapDevice* iBackDevice;
    CFbsBitGc* iBackGc;

    // Timer for note animation
    CPeriodic* iTimer;

    // Audio player
    CMdaAudioPlayerUtility* iAudioPlayer;
    TBool iAudioReady;
    TBool iPreferMidi;
    TBool iIsMidiAudio;
    TBuf<24> iAudioStatus;

    // Song chart and timeline
    TNote iNotes[KMaxNotes];
    TInt iNoteCount;
    TUint iStartTick;
    TInt32 iSongTimeMs;
    TBool iIsPlaying;

    // Score, combo, lane states & effects
    TGameState iState;
    TInt iScore;
    TInt iCombo;
    TInt iMaxCombo;
    TInt iPerfectCount;
    TInt iGoodCount;
    TInt iMissCount;
    TBuf<16> iFeedbackText;
    TRgb iFeedbackColor;
    TInt iFeedbackTimer;
    TBool iLanePressed[4];
    TInt iHitFlash[4];

    // Volume (0..10) & audio offset (ms)
    TInt iVolumeLevel;
    TInt iVolumeBannerTimer;
    TInt32 iAudioOffsetMs;

    // Pause state
    TUint iPauseTick;
    TInt iPauseSelection;

    // High scores for current song (4 difficulties)
    TInt32 iBestScores[4];
    TChar iBestRanks[4];
    TBool iNewHighScore;

    // Song select & difficulty
    TBuf<64> iSongNames[KMaxSongs];
    TFileName iSongPaths[KMaxSongs];
    TInt iSongCount;
    TInt iSelectedSong;
    TInt iSongScroll;
    TInt iDifficulty;

    // Key configuration
    TInt iKeyScanCodes[4];
    TInt iConfigStep;

    // About screen
    TInt iAboutScrollOffset;
    TGameState iPrevState;

    // Splash screen
    TInt iSplashStage;
    TInt iSplashAlpha;
    TInt iSplashPhase;
    TInt iSplashTimer;

    // Star Power / Overdrive
    TInt iStarEnergy;
    TBool iStarActive;
    TInt iStarDrainCounter;

    // Dynamic vibration (vibractrl.dll)
    RLibrary iVibraLib;
    TBool iVibraLoaded;
    CVibraControl* iVibraControl;

    // Song loading & playback
    void LoadSongL();
    void StartSongL();
    void StopAudio();
    void TriggerVibrate(TInt aDurationMs);
    void ScanSongs();
    void ScanSongsInDir(const TDesC& aBaseDir);
    TBool FindFirstFileByMask(const TDesC& aDir, const TDesC& aMask, TFileName& aOutPath);
    void AdjustVolume(TInt aDelta);
    void AdjustAudioOffset(TInt32 aDelta);
    void ApplyAudioVolume();
    void EnterPause();
    void ResumeFromPause();

    // Timer callback and rendering
    static TInt TimerCallback(TAny* aPtr);
    void UpdateNotes();
    void DrawCurrentState();
    void DrawGame();
    void DrawPause();
    void DrawResults();
    void DrawSongSelect();
    void DrawVolumeBanner();
    void DrawKeyConfig();
    void DrawAbout();
    void DrawAudioOffset();
    void DrawSplash();
    TRgb FadeColor(TRgb aColor, TInt aAlpha) const;
    void HandleLanePress(TInt aLane);
    TInt ComboMultiplier() const;
    TChar ComputeRank(TInt& aAccuracyOut) const;
    void CheckHighScore();
    TRgb LaneColor(TInt aLane) const;
    void LoadSettings();
    void SaveSettings();
    void GetScoreFilePath(TFileName& aOutPath) const;
    void LoadSongScores();
    void SaveSongScores();
    };

#endif // __MYGAMEVIEW_H__

