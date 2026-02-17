#include "dx11_renderer.h"

#include <dxgi.h>

#include <iostream>
#include <print>


using winrt::hresult;
using winrt::com_ptr;


namespace {


constexpr auto operator""_KB(unsigned long long kb) noexcept -> double {
  return kb * 1024;
}

constexpr auto operator""_MB(unsigned long long mb) noexcept -> double {
  return operator""_KB(mb) * 1024;
}

constexpr auto operator""_GB(unsigned long long gb) noexcept -> double {
  return operator""_MB(gb) * 1024;
}

constexpr auto operator""_TB(unsigned long long tb) noexcept -> double {
  return operator""_GB(tb) * 1024;
}


} // namespace


auto DX11Renderer::dumpAdapters() noexcept -> hresult {
  auto factory = com_ptr<IDXGIFactory>{};
  if (auto const hr = CreateDXGIFactory(IID_PPV_ARGS(&factory)); FAILED(hr)) {
    return hr;
  }

  for (auto index = UINT{};; ++index) {

    auto adapter = com_ptr<IDXGIAdapter>{};
    if (auto const hr = factory->EnumAdapters(index, adapter.put()); FAILED(hr)) {
      if (hr == DXGI_ERROR_NOT_FOUND) {
        break;
      }
      return hr;
    }

    std::println("==================== Adapter {} ====================", index);

    auto desc = DXGI_ADAPTER_DESC{};
    if (auto const hr = adapter->GetDesc(&desc); FAILED(hr)) {
      return hr;
    }

    std::wcout << std::format(L"Description: {}\nVendorId: {}\nDeviceId: {}\nSubSysId: {}\n"
                              L"Revision: {}\nDedicatedVideoMemory: {:.0f}MB\n"
                              L"DedicatedSystemMemory: {:.0f}MB\nSharedSystemMemory: {:.0f}MB\n\n",
                              desc.Description, desc.VendorId, desc.DeviceId, desc.SubSysId, desc.Revision,
                              desc.DedicatedVideoMemory / 1_MB, desc.DedicatedSystemMemory / 1_MB,
                              desc.SharedSystemMemory / 1_MB);
  }

  return S_OK;
}
