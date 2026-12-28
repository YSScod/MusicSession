#include <e32std.h>
#include <e32base.h>
#include <aknappui.h>
#include <eikenv.h>

#include "..\inc\MyGameAppUi.h"
#include "..\inc\MyGame.hrh"

void CMyGameAppUi::ConstructL()
    {
    BaseConstructL();

    iView = CMyGameView::NewLC();
    AddToStackL(iView);
    CleanupStack::Pop(); // iView
    }

CMyGameAppUi::~CMyGameAppUi()
    {
    if (iView)
        {
        RemoveFromStack(iView);
        delete iView;
        }
    }

void CMyGameAppUi::HandleCommandL(TInt aCommand)
    {
    switch (aCommand)
        {
        case EEikCmdExit:
        case EAknSoftkeyExit:
            {
            Exit();
            break;
            }

        case EMyGameCmdExit:
            {
            Exit();
            break;
            }

        case EMyGameCmdSelectSong:
            {
            if (iView)
                {
                iView->ShowSongSelect();
                }
            break;
            }

        case EMyGameCmdNewGame:
            {
            if (iView)
                {
                iView->ResetGame();
                }
            break;
            }

        case EMyGameCmdControls:
            {
            if (iView)
                {
                iView->StartKeyConfig();
                }
            break;
            }

        case EMyGameCmdPause:
            {
            if (iView)
                {
                iView->TogglePause();
                }
            break;
            }

        case EMyGameCmdVolume:
            {
            if (iView)
                {
                iView->CycleVolume();
                }
            break;
            }

        case EMyGameCmdAudioOffset:
            {
            if (iView)
                {
                iView->ShowAudioOffset();
                }
            break;
            }

        case EMyGameCmdAbout:
            {
            if (iView)
                {
                iView->ShowAbout();
                }
            break;
            }

        default:
            {
            break;
            }
        }
    }

void CMyGameAppUi::HandleStatusPaneSizeChangeL()
    {
    }
