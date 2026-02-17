#pragma once


#include <winrt/base.h>


class DX11Renderer final {
public:
  static auto dumpAdapters() noexcept -> winrt::hresult;
};
