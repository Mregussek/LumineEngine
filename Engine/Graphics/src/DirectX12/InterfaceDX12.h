#pragma once

#include <wrl/client.h>
#include <d3d12.h>

#include "GraphicsSpecification.h"
#include "Context/ContextDX12.h"
#include "Commands/CommandsDX12.h"
#include "Synchronization/SynchronizationDX12.h"

using Microsoft::WRL::ComPtr;


namespace lumine::graphics::dx12
{

class InterfaceDX12 {
public:

	void Initialize(const GraphicsSpecification& specs);
	void Close();

	void Present();

private:

	void PrepareCommands();

private:

	ContextDX12 m_Context{};

	DxCommandList m_DxCmdList{};
	DxFence m_DxFence{};
	ComPtr<ID3D12PipelineState> m_pipelineState{ nullptr };

	bool m_bInitialized{ false };

};

}
