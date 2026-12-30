// Each capture texture has exactly one level. Hold its surface reference
// until the texture is retired, including device resets and size changes.
struct SplitCapture {
    IDirect3DTexture9* image = nullptr;
    IDirect3DSurface9* surface = nullptr;
    bool attempted = false;
    bool captured = false;

    void Release() {
        if (surface) surface->Release();
        if (image) image->Release();
        *this = {};
    }

    void BeginFrame() { attempted = captured = false; }

    HRESULT Copy(IDirect3DDevice9* device, IDirect3DSurface9* source, const D3DSURFACE_DESC& desc) {
        attempted = true;
        captured = false;
        if (!image) {
            HRESULT result = device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET,
                                                    desc.Format, D3DPOOL_DEFAULT, &image, nullptr);
            if (SUCCEEDED(result) && image) result = image->GetSurfaceLevel(0, &surface);
            if (FAILED(result) || !surface) {
                Release();
                attempted = true;
                return FAILED(result) ? result : D3DERR_INVALIDCALL;
            }
        }
        const HRESULT result = device->StretchRect(source, nullptr, surface, nullptr, D3DTEXF_NONE);
        captured = SUCCEEDED(result);
        return result;
    }
};
