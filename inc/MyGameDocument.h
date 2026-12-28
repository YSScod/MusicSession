#ifndef __MYGAMEDOCUMENT_H__
#define __MYGAMEDOCUMENT_H__

#include <akndoc.h>
#include "MyGame.hrh"

class CMyGameAppUi;

class CMyGameDocument : public CAknDocument
    {
public:
    static CMyGameDocument* NewL(CEikApplication& aApp);
    static CMyGameDocument* NewLC(CEikApplication& aApp);
    virtual ~CMyGameDocument();

public: // from CEikDocument
    CEikAppUi* CreateAppUiL();

private:
    CMyGameDocument(CEikApplication& aApp);
    void ConstructL();
    };

#endif // __MYGAMEDOCUMENT_H__
