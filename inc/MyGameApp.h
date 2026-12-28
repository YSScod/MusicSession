#ifndef __MYGAMEAPP_H__
#define __MYGAMEAPP_H__

#include <aknapp.h>
#include "MyGame.hrh"

class CMyGameDocument;

class CMyGameApp : public CAknApplication
    {
public: // from CEikApplication
    TUid AppDllUid() const;
    CApaDocument* CreateDocumentL();

public: // new functions
    static CMyGameApp* NewL();
    static CMyGameApp* NewLC();
    void RunApplicationL();

public: // constructor
    CMyGameApp();

private:
    void ConstructL();
    };

#endif // __MYGAMEAPP_H__

