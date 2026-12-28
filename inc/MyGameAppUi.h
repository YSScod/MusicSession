#ifndef __MYGAMEAPPUI_H__
#define __MYGAMEAPPUI_H__

#include <aknappui.h>
#include "MyGame.hrh"
#include "MyGameView.h"

class CMyGameAppUi : public CAknAppUi
    {
public:
    void ConstructL();
    virtual ~CMyGameAppUi();

private: // from CEikAppUi
    void HandleCommandL(TInt aCommand);
    void HandleStatusPaneSizeChangeL();

private:
    CMyGameView* iView;
    };

#endif // __MYGAMEAPPUI_H__
