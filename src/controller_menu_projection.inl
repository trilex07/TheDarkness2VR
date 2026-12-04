#ifdef D2VR_MATCHED_CAPTURE
// Flash in the gameplay eye images scales around the center of the native
// viewport. Keep the beam tip in that same pixel space; a world-space quad
// would be projected separately by the runtime using its own eye poses/FOV.
static void DrawProjectedMenuPointer(ID3D11Texture2D* target,unsigned eye,
                                    const XrCompositionLayerProjectionView& view) {
    if(!ControllerMenuEnabled())return;
    AcquireSRWLockShared(&g_menuSurfaceLock);
    const MenuSurface source=g_menuSurface;
    ReleaseSRWLockShared(&g_menuSurfaceLock);
    if(!source.valid || !source.projectedViewport || !source.flashTexture ||
       source.frame!=g_trackedFrame.id || source.space!=g_xrSpace)return;
    const auto& extent=view.subImage.imageRect.extent;
    const int w=extent.width,h=extent.height;
    d2vr_menu::Surface surface{1,source.frame,source.space,source.pose,source.width,source.height,
                               {0,0,uint32_t(w),uint32_t(h)}};
    d2vr_menu::Hit hit;
    const auto& controller=g_hands[1].aim;
    if(!d2vr_menu::ControllerHit(surface,controller,true,g_xrSpace,hit))return;

    float sx=1,sy=1;
    if(g_scale2DContent) {
        const auto params=MakeEyeParams(g_stereoDebugMode==4?1-eye:eye);
        sx=params.fovScaleX;sy=params.fovScaleY;
        NativeCameraUiScale(sx,sy);
    }
    const double tipX=(.5+(hit.u-.5)*sx)*w,tipY=(.5+(hit.v-.5)*sy)*h;
    using namespace d2vr_menu::detail;
    double q[4];
    if(!Pose(view.pose,q) || !(tipX>=0 && tipX<w && tipY>=0 && tipY<h))return;
    q[0]=-q[0];q[1]=-q[1];q[2]=-q[2];
    const V origin{view.pose.position.x,view.pose.position.y,view.pose.position.z};
    const V start=Rotate(q,Add({controller.position.x,controller.position.y,controller.position.z},Scale(origin,-1)));
    const V end=Rotate(q,Add({hit.point.x,hit.point.y,hit.point.z},Scale(origin,-1)));
    if(end.z>=-.05)return;
    const auto clipped=start.z>-.05?Add(start,Scale(Add(end,Scale(start,-1)),(-.05-start.z)/(end.z-start.z))):start;
    const double left=std::tan(view.fov.angleLeft),right=std::tan(view.fov.angleRight);
    const double up=std::tan(view.fov.angleUp),down=std::tan(view.fov.angleDown);
    const double fromX=(clipped.x/-clipped.z-left)*w/(right-left);
    const double fromY=(up-clipped.y/-clipped.z)*h/(up-down);
    const double dx=fromX-tipX,dy=fromY-tipY;
    if(!std::isfinite(dx) || !std::isfinite(dy))return;
    double visible=1;
    if(dx!=0)visible=std::min(visible,((dx>0?w-1.:0.)-tipX)/dx);
    if(dy!=0)visible=std::min(visible,((dy>0?h-1.:0.)-tipY)/dy);
    const double length=std::max(std::fabs(dx),std::fabs(dy))*visible;
    const int steps=std::max(1,int(std::ceil(length/2)));
    std::vector<D3D11_RECT> rectangles;
    rectangles.reserve(steps+1);
    const auto add=[&](double x,double y,int radius) {
        const int px=int(x),py=int(y);
        rectangles.push_back({std::max(0,px-radius),std::max(0,py-radius),
                              std::min(w,px+radius+1),std::min(h,py+radius+1)});
    };
    for(int i=1;i<=steps;++i) {
        const double t=visible*i/steps;
        add(tipX+t*dx,tipY+t*dy,1);
    }
    add(tipX,tipY,4);

    Microsoft::WRL::ComPtr<ID3D11DeviceContext1> context;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
    const HRESULT contextResult=g_ctx11->QueryInterface(IID_PPV_ARGS(context.GetAddressOf()));
    D3D11_TEXTURE2D_DESC texture{};
    target->GetDesc(&texture);
    D3D11_RENDER_TARGET_VIEW_DESC colorView{};
    colorView.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
    colorView.Format=texture.Format;
    // Runtimes can use typeless backing textures for a submitted sRGB format.
    if(texture.Format==DXGI_FORMAT_B8G8R8A8_TYPELESS)colorView.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    if(texture.Format==DXGI_FORMAT_R8G8B8A8_TYPELESS)colorView.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    const HRESULT viewResult=g_dev11->CreateRenderTargetView(target,&colorView,rtv.GetAddressOf());
    static int lastTip[2][2]={{-1,-1},{-1,-1}};
    static unsigned reports[2]{};
    if(reports[eye]<8 && (std::abs(lastTip[eye][0]-int(tipX))>8 || std::abs(lastTip[eye][1]-int(tipY))>8)) {
        ++reports[eye];lastTip[eye][0]=int(tipX);lastTip[eye][1]=int(tipY);
        Log("[ProjectedMenuPointer] eye=%u uv=(%.4f,%.4f) scale=(%.4f,%.4f) tip=(%.1f,%.1f)/%dx%d context=%08X view=%08X spans=%u",
            eye,hit.u,hit.v,sx,sy,tipX,tipY,w,h,unsigned(contextResult),unsigned(viewResult),unsigned(rectangles.size()));
    }
    if(FAILED(contextResult) || FAILED(viewResult))return;
    constexpr float color[]{1.f,.04f,.04f,1.f};
    context->ClearView(rtv.Get(),color,rectangles.data(),UINT(rectangles.size()));
}
#endif
