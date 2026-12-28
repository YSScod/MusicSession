#include <e32std.h>
#include <e32base.h>
#include <akndoc.h>

#include "..\inc\MyGameDocument.h"
#include "..\inc\MyGameAppUi.h"

CMyGameDocument* CMyGameDocument::NewL(CEikApplication& aApp)
    {
    CMyGameDocument* self = NewLC(aApp);
    CleanupStack::Pop();
    return self;
    }

CMyGameDocument* CMyGameDocument::NewLC(CEikApplication& aApp)
    {
    CMyGameDocument* self = new (ELeave) CMyGameDocument(aApp);
    CleanupStack::PushL(self);
    self->ConstructL();
    return self;
    }

CMyGameDocument::CMyGameDocument(CEikApplication& aApp)
    : CAknDocument(aApp)
    {
    }

void CMyGameDocument::ConstructL()
    {
    }

CMyGameDocument::~CMyGameDocument()
    {
    }

CEikAppUi* CMyGameDocument::CreateAppUiL()
    {
    return new (ELeave) CMyGameAppUi;
    }
