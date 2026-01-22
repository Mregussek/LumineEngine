#include "Synchronization/SynchronizationDX12.h"
#include "LoggerDX12.h"
#include "UtilitiesDX12.h"

#include <wrl/client.h>
#include <d3d12.h>

using Microsoft::WRL::ComPtr;


namespace lumine::graphics::dx12
{


void DxFenceEvent::Create()
{
	LoggerDX12::trace("Creating");

	m_Handle = ::CreateEvent(NULL, FALSE, FALSE, NULL);
	if (not m_Handle)
	{
		ThrowIfFailed(HRESULT_FROM_WIN32(GetLastError()));
	}

	m_bCreated = true;
	LoggerDX12::debug("Created");
}


void DxFenceEvent::Close()
{
	LoggerDX12::trace("Closing");

	if (m_bCreated)
	{
		CloseHandle(m_Handle);
	}

	m_bCreated = false;
	LoggerDX12::debug("Closed");
}


void DxFenceEvent::Wait() const
{
	WaitForSingleObject(m_Handle, INFINITE);
}


void DxFence::Create(const ComPtr<ID3D12Device10>& pDevice)
{
	LoggerDX12::trace("Creating");

	HRESULT hr = pDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_pHandle));
	ThrowIfFailed(hr);

	m_ValueSubmitted = 0;
	m_ValueAvailable = 1;

	m_DxEvent.Create();

	LoggerDX12::debug("Created");
}


void DxFence::Close()
{
	LoggerDX12::trace("Closing");

	m_DxEvent.Close();

	LoggerDX12::debug("Closed");
}


void DxFence::UpdateValue()
{
	m_ValueSubmitted = m_ValueAvailable;
	m_ValueAvailable++;
}


bool DxFence::IsSubmittedWorkCompleted() const
{
	return m_pHandle->GetCompletedValue() >= m_ValueSubmitted;
}


void DxFence::Wait() const
{
	HRESULT hr = m_pHandle->SetEventOnCompletion(m_ValueSubmitted, m_DxEvent.Handle());
	ThrowIfFailed(hr);
	m_DxEvent.Wait();
}

}
