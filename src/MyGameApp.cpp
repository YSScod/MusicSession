#include <e32std.h>
#include <e32base.h>
#include <eikapp.h>

#include "..\inc\MyGameApp.h"
#include "..\inc\MyGameDocument.h"

EXPORT_C CApaApplication* NewApplication()
    {
    return new CMyGameApp;
    }

CMyGameApp* CMyGameApp::NewL()
    {
    CMyGameApp* self = NewLC();
    CleanupStack::Pop();
    return self;
    }

CMyGameApp* CMyGameApp::NewLC()
    {
    CMyGameApp* self = new (ELeave) CMyGameApp();
    CleanupStack::PushL(self);
    self->ConstructL();
    return self;
    }

CMyGameApp::CMyGameApp()
    {
    }

void CMyGameApp::ConstructL()
    {
    }

TUid CMyGameApp::AppDllUid() const
    {
    return TUid::Uid(0x01234567);
    }

CApaDocument* CMyGameApp::CreateDocumentL()
    {
    return CMyGameDocument::NewL(*this);
    }

void CMyGameApp::RunApplicationL()
    {
    // Framework entry point — called from E32Main via MainL()
    }
