#include "UtilitiesDX12.h"

#include <string>
#include <format>
#include <system_error>
#include <stdexcept>
#include <dxgi1_6.h>


namespace lumine::graphics::dx12
{

std::string GetGpuNameStr(const DXGI_ADAPTER_DESC3& adapterDesc)
{
	std::wstring wstr(adapterDesc.Description);
	return std::string(wstr.begin(), wstr.end());
}


void ThrowIfFailed(HRESULT hr)
{
	if (FAILED(hr))
	{
		std::string errorMsg = std::system_category().message(hr);
		throw std::runtime_error(std::format("HRESULT failed: 0x{:08X} - {}", static_cast<unsigned long>(hr), errorMsg));
	}
}

}
