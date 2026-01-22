#pragma once

#include <memory>

#include "Window/IWindow.h"
#include "Types.h"


namespace lumine
{

class ToolsFactory {
public:

    virtual ~ToolsFactory();

public:

    bool Initialize();
    void Close();

public:

    Expected< std::shared_ptr<IWindow> > BuildWindow(const WindowDescription& description) const;

};

}
