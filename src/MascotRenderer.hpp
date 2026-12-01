#pragma once
#include "MascotModel.hpp"
#include "TextureLoader.hpp"
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace MikuMikuDesktopPerch
{
    // D3D12 renderer that draws one PMX model into a premultiplied-alpha
    // DirectComposition swap chain, so the window is per-pixel transparent. One renderer per
    // window; the renderers of a process share the GPU device.
    class MascotRenderer
    {
    public:
        // A camera-facing sparkle drawn over the model (warp effect). World units.
        struct Particle
        {
            std::array<float,3> position{};
            float size=0;                    // half the quad's side
            std::array<float,4> color{};     // straight alpha
            float angle=0;
            bool glow=false;                 // a soft round halo instead of a star (fire, magic)
            bool nearer=false;               // a star not cut by the thing it stands in (a halo never is)
        };
        static constexpr size_t MaxParticles=2048;
        // A light of fire or magic at a point (world units), fading out at radius: on the
        // geometry and the model, added to the scene's light.
        struct PointLight
        {
            float position[3]{};
            float radius=0;
            float color[3]{};
            bool onModel=true;   // false: the geometry only (a room's lamp would wash out her face)
        };
        static constexpr size_t MaxLights=8;
        // A ring spreading over water from (x, z): seconds since it began, how strong.
        struct Ripple {float x=0,z=0,age=0,strength=0;};
        static constexpr size_t MaxRipples=16;
        // Plain lit geometry in world space (SetGeometry): the dungeon's floor, walls and things.
        struct GeometryVertex
        {
            float position[3];
            float normal[3];
            float color[4];
            // A wall top that sinks when it would hide the hero (GeometryVS): its tile's middle
            // (x, z), how far it can sink (0: it stays), and 1 when floor lies straight beyond it.
            // On a monster (its sinking 0): where on the monster it is (x, y, -, z), for its grime.
            float wall[4];
            // Where on the geometry's texture (SetGeometryTexture) it is (u, v), and 1 in the
            // third when that texture is drawn on it (multiplied by the colour); 0: none.
            float uv[4];
        };

        ~MascotRenderer();
        // motionBlur: smear what moves along its motion since the last frame (a pass after the
        // model; see PostPS.hlsl), so low frame rates look less choppy.
        bool Initialize(HWND hwnd,unsigned width,unsigned height,int msaa,bool motionBlur,std::wstring& error);
        // The drawing rate: the smear is a share of one frame's worth of motion at this rate.
        void SetFrameRate(int fps){framePeriod=1.0/std::max(fps,1);}
        // Draw at this share of the window's pixels (at most 1) and scale the frame up to the
        // window in a last pass: very large sizes cost little more than the size this
        // resolution is capped at. Takes effect with the next Resize (or Initialize). Sizes and
        // points given to and returned from the renderer stay in window pixels.
        void SetResolutionScale(float scale){resolutionScale=std::clamp(scale,0.1f,1.0f);}
        bool LoadModel(const MascotModel& model,const std::wstring& toonDir,unsigned maxTextureSize,std::wstring& error);
        // Change the drawn size (call SetCamera afterwards). The buffers keep some headroom and
        // are only reallocated when the size outgrows them: a reallocation can show for a frame
        // out of step with the frame's position, a smaller drawn area never does.
        bool Resize(unsigned width,unsigned height,std::wstring& error);
        void SetCamera(DirectX::FXMVECTOR eye,DirectX::FXMVECTOR target,float fovY);
        // The nearest and farthest drawn (world units; 1 and 1000 normally): an outdoor scene
        // seen far off asks for more. Takes effect with the next SetCamera.
        void SetDepthRange(float nearest,float farthest){nearZ=std::max(nearest,0.01f);farZ=std::max(farthest,nearZ*2);}
        // MMD's self-shadow: the model shades itself from the light (a shadow map pass).
        void SetSelfShadow(bool on){selfShadow=on;}
        // Before Initialize: the self-shadow map's side (2048 normally; a renderer that never
        // draws self-shadow can ask for a small one and save its memory).
        void SetShadowMapSize(UINT size){shadowMapSize=std::max(16u,size);}
        // The colour cleared to (premultiplied): transparent normally, opaque for a scene.
        void SetBackground(float r,float g,float b,float a){background={r,g,b,a};}
        // Plain geometry drawn before the model and hidden by it as depth says (and hiding it).
        // Its pipeline is made on the first call, so renderers that never use it pay nothing.
        // Waits for the GPU; an empty list draws none.
        bool SetGeometry(const std::vector<GeometryVertex>& vertices);
        // Geometry that stays as it is while SetGeometry's changes (the room round a table), drawn
        // as that is. Waits for the GPU.
        bool SetRoomGeometry(const std::vector<GeometryVertex>& vertices);
        // Textured scenery drawn before the room (an outdoor scene's ground, sky and buildings):
        // vertices as SetGeometry's, drawn in stretches, each with a picture of its own (or the
        // geometry's texture, -1), tiled (wrapped): a vertex asks for it with 2 in uv.z (1 is
        // SetGeometryTexture's clamped picture). MaxSceneryTextures at most. Waits for the GPU;
        // empty lists: none.
        // group >= 0: drawn once at each of that group's places (SetSceneryInstances).
        struct SceneryDraw {UINT start=0,count=0;int texture=-1;int group=-1;};
        // A place for an instanced stretch: where (world), turned about the up axis, how big.
        struct SceneryInstance {float x=0,y=0,z=0,yaw=0,scale=1,clear=0,pad[2]{};};   // clear: 0 solid .. 1 gone (dithered)
        static constexpr size_t MaxSceneryInstances=4096;
        // This frame's places for each group of instanced stretches (the trees in view).
        void SetSceneryInstances(std::vector<std::vector<SceneryInstance>> groups){sceneryInstances=std::move(groups);}
        static constexpr size_t MaxSceneryTextures=24;
        bool SetScenery(const std::vector<GeometryVertex>& vertices,const std::vector<SceneryDraw>& draws,const std::vector<ImageRgba8>& textures);
        // The picture drawn on the geometry where its vertices ask for it (the mahjong tiles'
        // faces), with its mipmaps made here. Waits for the GPU.
        bool SetGeometryTexture(const ImageRgba8& image);
        // A picture laid over the whole frame (premultiplied RGBA, the drawn size; empty: none),
        // over the model and everything else: the mahjong table's hand, buttons and words.
        // Waits for the GPU.
        bool SetOverlay(const ImageRgba8& image);
        // A light around (x, z) on the ground that fades to darkness at radius, on the geometry
        // only (the dungeon's torch); radius 0: none.
        void SetTorch(float x,float z,float radius){torch={x,z,radius};}
        // The point lights this frame (MaxLights at most; the rest are left out).
        void SetLights(const std::vector<PointLight>& list);
        // Shallow water over the geometry's floors (a flooded dungeon floor): its clock in
        // seconds (for the small waves) and the rings on it (MaxRipples at most).
        void SetWater(bool on,float time,const std::vector<Ripple>& list);
        // The wind over the water (world units a second, x and z), for its waves.
        void SetWaterWind(float x,float z){waterWind={x,z};}
        // Geometry that changes every frame (the dungeon's monsters as they walk and strike),
        // drawn as SetGeometry's is, copied to the GPU each frame.
        void SetMovingGeometry(std::vector<GeometryVertex> vertices){moving=std::move(vertices);}
        // Light this frame, added to what is behind it and hiding nothing (a beam, a trail):
        // as SetMovingGeometry's, drawn after everything solid. Unlit vertices (colour alpha
        // 0.25) are what it is for; their colour is how bright.
        void SetGlowGeometry(std::vector<GeometryVertex> vertices){glowing=std::move(vertices);}
        // Shaped pieces (the chess men): one mesh holds every shape (SetPieceMesh), and each frame
        // gives the list of what is drawn of it (SetPieces): a stretch of the mesh, where it stands,
        // and its neck. A vertex follows the neck by its weight, as a PMX vertex two bones. Colour
        // alpha below 1 makes a soft shadow on what is under it (a blob, drawn before the rest).
        // Clear ones (crystal) are drawn after the model, in the list's order: far ones first;
        // glowing ones (an aura) after those, added to what is there.
        struct PieceVertex
        {
            float position[3];
            float normal[3];
            float color[4];
            float neck;
        };
        struct PieceDraw
        {
            UINT indexStart=0,indexCount=0;
            INT baseVertex=0;
            float world[12]{1,0,0,0, 0,1,0,0, 0,0,1,0};   // rows of a 3 by 4 matrix (column vectors)
            float neck[12]{1,0,0,0, 0,1,0,0, 0,0,1,0};    // applied before world
            float tint[4]{};                              // rgb glows; a: how strong a blob
            bool blob=false;
            bool clear=false;
            bool glow=false;
        };
        static constexpr size_t MaxPieces=128;
        // Its pipelines are made on the first call. Waits for the GPU.
        bool SetPieceMesh(const std::vector<PieceVertex>& vertices,const std::vector<std::uint32_t>& indices);
        void SetPieces(std::vector<PieceDraw> list){pieces=std::move(list);}
        // The model left out of the frame (the geometry still drawn): the camera is where she
        // stands (the dungeon's first-person view).
        void SetModelHidden(bool hidden){modelHidden=hidden;}
        // Where the light comes from, in degrees: around (0 in front, + to the viewer's
        // right) and up from the horizon.
        void SetLight(float azimuth,float elevation);
        // Display-only transform of the drawn model (identity normally); Project ignores it.
        void SetModelTransform(DirectX::FXMMATRIX world);
        void SetParticles(const std::vector<Particle>& list);
        // Shift the drawn frame by a fraction of a pixel (the window can only sit on whole
        // pixels); Project ignores it.
        void SetPixelOffset(float dx,float dy){pixelOffset={dx,dy};}
        // Where the frame sits inside the window, in whole pixels. Applied together with the next
        // Present, so the frame and its position change in the same composition.
        void SetVisualOffset(int x,int y);
        // World position to client-area pixels (y down).
        POINT Project(const std::array<float,3>& world) const;
        void Render(const MascotModel& model,float edgeScale);
        void WaitIdle();
        const std::wstring& AdapterName() const {return adapterName;}
        UINT SampleCount() const {return sampleCount;}   // MSAA samples actually drawn with (1: none)
        // The GPUs that can draw (the software one left out), as (id, name). The id is the
        // vendor and device ("10DE:249D"): it stays the same when the adapters' order changes.
        static std::vector<std::pair<std::wstring,std::wstring>> Gpus();
        // Draw on the GPU with this id; empty, or one not found: the one Windows picks for this
        // app (its graphics settings decide). Takes effect when the shared device is made.
        static void PreferGpu(std::wstring id){preferredGpu=std::move(id);}
        // Diagnostics: act as if on an old Intel driver ("old-driver"), a GPU that can only
        // resolve whole MSAA targets ("whole-resolve"), or one that draws nothing with MSAA
        // ("msaa-draws-nothing"). Before the shared device is made.
        static void SimulateQuirk(const std::wstring& quirk){simulatedQuirks+=quirk+L";";}
        // Why the GPU stopped taking work (TDR, a driver update or crash), S_OK while it runs.
        // Once set, nothing more is drawn: the device would have to be made again.
        HRESULT DeviceLost() const {return deviceLost;}
        // An Intel GPU with a driver too old to trust with MSAA (see SharedGpu): its id and
        // driver version ("8086:0412 20.19.15.4531"), empty otherwise. Anti-aliasing is off then.
        const std::wstring& OldDriver() const {return gpu?gpu->oldDriver:none;}
        // Draw without MSAA from now on: for a GPU whose driver draws nothing with it. False
        // when already without it, or when the targets could not be made again (DeviceLost set).
        bool DropMsaa(std::wstring& error);

        // Alpha (0-255) of the pixel under clientPoint, sampled a couple of frames ago.
        // Returns -1 while no sample is available.
        int AlphaAt(POINT clientPoint);

        // Diagnostics: read back the frame just rendered and save it as a PNG (premultiplied BGRA).
        bool SaveLastFrame(const std::wstring& path);
        // The frame just rendered, read back: premultiplied BGRA rows, width*4 bytes each.
        bool ReadLastFrame(std::vector<std::uint8_t>& pixels,UINT& width,UINT& height);
        // Visiting: while on, each frame drawn is also copied out without waiting for the GPU;
        // TakeCapture gives the newest copy finished since the last call (premultiplied BGRA
        // rows, width*4 bytes each), false when none is new.
        // frame: which one it is (FramesRendered as it was right after drawing it), so what was
        // measured for that frame goes with it.
        void SetCapture(bool on){captureOn=on;}
        bool TakeCapture(std::vector<std::uint8_t>& pixels,UINT& width,UINT& height,std::uint64_t& frame);
        std::uint64_t FramesRendered() const {return framesRendered;}

    private:
        static constexpr UINT FrameCount=2;
        struct Texture
        {
            Microsoft::WRL::ComPtr<ID3D12Resource> resource;
            bool valid=false;
        };
        struct Frame
        {
            Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
            Microsoft::WRL::ComPtr<ID3D12Resource> upload;   // persistently mapped: CBs, bones, dynamic VB
            std::uint8_t* mapped=nullptr;
            Microsoft::WRL::ComPtr<ID3D12Resource> readback; // 1 pixel for click-through hit testing
            // SetCapture's copy of the whole frame (made on first use, grown as needed).
            Microsoft::WRL::ComPtr<ID3D12Resource> capture;
            UINT64 captureCapacity=0;
            UINT captureWidth=0,captureHeight=0,capturePitch=0;
            bool captured=false;   // a copy was recorded with this slot's last frame
            std::uint64_t captureFrame=0;
            UINT64 fenceValue=0;
            std::uint64_t dynamicRevision=0;
            POINT hitPoint{-1,-1};
            // SetMovingGeometry's vertices this frame (made on first use, grown as needed).
            Microsoft::WRL::ComPtr<ID3D12Resource> moving;
            std::uint8_t* movingMapped=nullptr;
            size_t movingCapacity=0;   // vertices
            // SetSceneryInstances' places this frame (made on first use).
            Microsoft::WRL::ComPtr<ID3D12Resource> instances;
            std::uint8_t* instancesMapped=nullptr;
            // SetGlowGeometry's (as moving's).
            Microsoft::WRL::ComPtr<ID3D12Resource> glow;
            std::uint8_t* glowMapped=nullptr;
            size_t glowCapacity=0;
            // SetPieces' list this frame (made on first use).
            Microsoft::WRL::ComPtr<ID3D12Resource> pieceInstances;
            std::uint8_t* pieceInstancesMapped=nullptr;
        };

        bool CreatePipelines(std::wstring& error);
        void WritePassDescriptors();
        bool CreateRenderTargets(std::wstring& error);
        bool UploadBuffer(const void* data,size_t size,Microsoft::WRL::ComPtr<ID3D12Resource>& buffer,D3D12_RESOURCE_STATES finalState);
        bool UploadTexture(const ImageRgba8& image,Texture& texture);
        void BeginUploads();
        void FinishUploads();
        void WaitForFence(UINT64 value);

        HWND hwnd=nullptr;
        unsigned width=0,height=0;                 // drawn area, at the top left of the buffers
        unsigned windowWidth=0,windowHeight=0;     // the window's size (the back buffer's drawn area)
        bool captureOn=false,captureFresh=false;   // SetCapture, and a copy not yet taken
        std::vector<std::uint8_t> capturePixels;
        UINT capturedWidth=0,capturedHeight=0;
        std::uint64_t capturedFrame=0,framesRendered=0;
        float resolutionScale=1;
        unsigned bufferWidth=0,bufferHeight=0;     // allocated size of the drawing targets (>= width, height)
        unsigned swapWidth=0,swapHeight=0;         // allocated size of the back buffers (>= windowWidth, windowHeight)
        std::array<bool,FrameCount> clearWhole{};  // back buffer still holds a larger frame
        UINT sampleCount=1;
        std::wstring adapterName;
        HRESULT deviceLost=S_OK;
        bool modelHidden=false;
        std::vector<GeometryVertex> moving,glowing;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> glowPso;
        DirectX::XMFLOAT2 waterWind{};
        std::vector<PieceDraw> pieces;

        // The GPU device, shared by every renderer in the process (one per character): each
        // character's own device would hold its own copy of the driver's state.
        struct Gpu
        {
            Microsoft::WRL::ComPtr<IDXGIFactory6> factory;
            Microsoft::WRL::ComPtr<ID3D12Device> device;
            std::wstring adapterName;
            std::wstring oldDriver;
            bool regionResolve=true;   // ResolveSubresourceRegion can be used (else ResolveSubresource)
        };
        static inline const std::wstring none;
        static std::shared_ptr<Gpu> SharedGpu(std::wstring& error);
        static inline std::wstring preferredGpu,simulatedQuirks;
        std::shared_ptr<Gpu> gpu;
        Microsoft::WRL::ComPtr<IDXGIFactory6> factory;
        Microsoft::WRL::ComPtr<ID3D12Device> device;
        Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
        Microsoft::WRL::ComPtr<IDXGISwapChain3> swapChain;
        Microsoft::WRL::ComPtr<IDCompositionDevice> composition;
        Microsoft::WRL::ComPtr<IDCompositionTarget> compositionTarget;
        Microsoft::WRL::ComPtr<IDCompositionVisual> compositionVisual;
        Microsoft::WRL::ComPtr<ID3D12Fence> fence;
        HANDLE fenceEvent=nullptr;
        UINT64 nextFenceValue=1;
        Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList;
        Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList1> commandList1;   // for ResolveSubresourceRegion
        std::array<Frame,FrameCount> frames;
        std::array<Microsoft::WRL::ComPtr<ID3D12Resource>,FrameCount> backBuffers;
        Microsoft::WRL::ComPtr<ID3D12Resource> msaaTarget,depthTarget;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvHeap,dsvHeap,srvHeap;
        UINT rtvStride=0,srvStride=0;

        Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> modelCullPso,modelDoubleSidedPso,edgePso,particlePso,shadowPso,blurPso,upscalePso;
        // Self-shadow map (depth from the light), sampled by the model shader.
        UINT shadowMapSize=2048;
        Microsoft::WRL::ComPtr<ID3D12Resource> shadowMap;
        bool selfShadow=true;
        DirectX::XMFLOAT3 lightDir{-0.5f,-1.0f,0.5f};   // the way the light travels (MMD's default)

        // With motion blur or a scaled-up frame, the model is drawn into sceneColor (through
        // msaaTarget with MSAA), with its screen motion in sceneMotion (msaaMotion) for the blur,
        // then smeared and/or scaled up into the back buffer (blurredColor holds the smeared
        // frame when both). The motion is measured against last frame's camera, bones and place
        // on screen.
        static constexpr DXGI_FORMAT MotionFormat=DXGI_FORMAT_R16G16_FLOAT;
        bool motionBlur=false;
        Microsoft::WRL::ComPtr<ID3D12Resource> sceneColor,sceneMotion,msaaMotion,blurredColor;
        DirectX::XMFLOAT2 lastScale{1,1};   // drawn pixels per window pixel last frame
        bool history=false;   // last frame's state below is usable
        DirectX::XMFLOAT4X4 lastViewProj{};
        DirectX::XMFLOAT2 lastViewport{};
        DirectX::XMFLOAT2 lastScreenOffset{};
        std::vector<std::uint8_t> lastBones;
        double framePeriod=1/30.0;
        LARGE_INTEGER lastRenderTime{};

        // Upload batching for load-time resources.
        Microsoft::WRL::ComPtr<ID3D12CommandAllocator> uploadAllocator;
        std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> pendingUploads;

        // Model resources.
        Microsoft::WRL::ComPtr<ID3D12Resource> staticVertexBuffer,indexBuffer;
        // SetGeometry's.
        Microsoft::WRL::ComPtr<ID3D12PipelineState> geometryPso;
        Microsoft::WRL::ComPtr<ID3D12Resource> geometryBuffer,roomBuffer,sceneryBuffer;
        std::vector<SceneryDraw> sceneryDraws;
        std::vector<std::vector<SceneryInstance>> sceneryInstances;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> geometryInstPso;
        std::vector<Texture> sceneryTextures;
        UINT roomCount=0;
        // SetPieceMesh's.
        Microsoft::WRL::ComPtr<ID3D12PipelineState> piecePso,pieceBlobPso,pieceClearBackPso,pieceClearFrontPso,pieceGlowPso;
        Microsoft::WRL::ComPtr<ID3D12Resource> pieceVertexBuffer,pieceIndexBuffer;
        UINT pieceVertexCount=0,pieceIndexCount=0;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> overlayPso;
        bool WriteGeometryDescriptors();
        UINT geometryCount=0;
        std::array<float,4> background{0,0,0,0};
        DirectX::XMFLOAT3 torch{0,0,0};
        std::vector<PointLight> lights;
        bool water=false;
        float waterTime=0;
        std::vector<Ripple> ripples;
        std::vector<Texture> textures;
        std::array<Texture,10> sharedToons;
        Texture white;
        Texture geometryTexture,overlay;   // SetGeometryTexture's, SetOverlay's
        size_t boneCount=0,vertexCount=0,materialCount=0;
        size_t sceneOffset=0,materialOffset=0,boneOffset=0,dynamicOffset=0,particleOffset=0,uploadSize=0;

        DirectX::XMFLOAT4X4 view{},projection{};
        DirectX::XMFLOAT3 cameraEye{},cameraTarget{};
        float cameraFovY=0.5f;
        float nearZ=1,farZ=1000;
        DirectX::XMFLOAT4X4 modelWorld{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        std::vector<Particle> particles;
        DirectX::XMFLOAT2 pixelOffset{};
        POINT visualOffset{},appliedVisualOffset{};
        int lastAlpha=-1;
        UINT lastRenderedIndex=0;
    };
}
