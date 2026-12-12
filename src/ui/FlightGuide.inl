// Pause-only diagrams. Draw into the same cached D2D target as the menu so
// switching device, district or display size needs no extra GPU resources.
void InGameMenu::DrawFlightGuide() {
    // Keep a clear column for the title (wider than the menu hit boxes).
    // Anchor the guide at the right even on an ultrawide display.
    constexpr float width = 880, height = 532;
    const auto last = Item(Choices()-1);
    const float right = w_ * .946f;
    const float zoom = std::min(1.f, (right-last.left-530.f)/width);
    // Align the two headings and leave the chase camera's lower centre open.
    const float top = Item(0).top - 286;
    const auto canvas = D2D1::Matrix3x2F::Scale(scale_,scale_);
    target_->SetTransform(D2D1::Matrix3x2F::Scale(zoom,zoom) *
                          D2D1::Matrix3x2F::Translation(right-width*zoom,top) * canvas);

    constexpr unsigned white = 0xf7fbff;
    Box({0,0,width,height},0,0x040d1c,.91f);
    Line(0,0,width,0,Edge,.32f);
    Line(0,0,108,0,Gold,1,4);
    Text(L"飞行操控",{36,10,260,78},27,white,true);
    Text(gamepad_ ? L"XBOX  手柄" : L"键盘与鼠标",{516,10,842,78},20,Gold,true,
         DWRITE_TEXT_ALIGNMENT_TRAILING);
    Line(36,86,844,86,Edge,.24f);
    if (gamepad_) DrawPadGuide();
    else DrawKeyboardGuide();
    target_->SetTransform(canvas);

    // The two menu actions stay with the menu, separate from flight controls.
    const float x = last.left, y = last.bottom + 54;
    if (gamepad_) {
        PadKey(L"A",x+13,y);
        PadKey(L"B",x+140,y);
    } else {
        Keycap(L"Enter",x,y,72);
        Keycap(L"Esc",x+160,y,56);
    }
    const float confirm = x+(gamepad_ ? 38.f : 86.f);
    const float resume = x+(gamepad_ ? 165.f : 230.f);
    Text(L"确认",{confirm,y-20,confirm+73,y+20},19,white,true);
    Text(L"继续飞行",{resume,y-20,resume+128,y+20},19,white,true);
}

void InGameMenu::Keycap(std::wstring_view key, float x, float y, float width) {
    const Rect face{x,y-17,x+width,y+15};
    Box({x,y-16,x+width,y+18},5,0x64879a,.9f);
    Box(face,5,0x152a3e,1);
    Box(face,5,0xaadce9,.82f,true);
    Text(key,face,key.size() > 2 ? 17.f : 20.f,0xeaffff,true,DWRITE_TEXT_ALIGNMENT_CENTER);
}

void InGameMenu::DrawKeyboardGuide() {
    // The caps always follow the same order as the paired actions.
    const auto pair = [&](float y, const wchar_t* a, const wchar_t* b,
                          const wchar_t* action, float wa=48, float wb=48) {
        Keycap(a,40,y,wa);
        if (b) Keycap(b,50+wa,y,wb);
        Text(action,{215,y-24,414,y+24},22,Ivory,true);
    };
    const auto single = [&](float y, const wchar_t* key, const wchar_t* action) {
        Keycap(key,489,y,54);
        Text(action,{578,y-24,844,y+24},22,Ivory,true);
    };
    Line(440,119,440,426,Edge,.16f);
    pair(132,L"W",L"S",L"油门  /  刹车");
    pair(188,L"A",L"D",L"左转  /  右转");
    pair(244,L"↑",L"↓",L"抬头  /  低头");
    pair(300,L"Q",L"E",L"左移  /  右移");
    pair(356,L"空格",L"Ctrl",L"上升  /  下降",70,66);
    pair(412,L"Shift",nullptr,L"增压",88);
    single(132,L"V",L"切换视角");
    single(188,L"R",stats_.active ? L"复位  +2 秒" : L"回到起点");
    single(244,stats_.active ? L"G" : L"F2",stats_.active ? L"最佳航迹" : L"切换街区");
    single(300,L"H",L"切换仪表");
    single(356,L"F",L"摄影模式");
    single(412,L"U",L"切换天气");
    Line(36,456,844,456,Edge,.24f);
    // Split mouse shells distinguish click-to-lock from hold-to-steer.
    const auto mouse = [&](float x, bool left, const wchar_t* action) {
        Box({x,476,x+28,513},13,0x193047,1);
        Box({x,476,x+28,513},13,Mist,1,true);
        const float button = x+(left ? 3.f : 15.f);
        Box({button,480,button+10,493},5,Aqua,1);
        Line(x+14,476,x+14,495,Mist,.75f);
        Line(x,495,x+28,495,Mist,.75f);
        Text(action,{x+42,471,x+198,516},18,Edge,true);
    };
    mouse(40,true,L"左键锁定方向");
    mouse(239,false,L"按住右键操控");
    Keycap(L"[",465,494,36);
    Keycap(L"]",507,494,36);
    Text(L"调整时刻",{557,471,669,516},18,Edge,true);
    Keycap(L"P",685,494,40);
    Text(L"时间流逝",{739,471,845,516},18,Edge,true);
}

void InGameMenu::DrawPadGuide() {
    constexpr unsigned ink = 0x071323, rim = 0x8bafc7, frost = 0xd5f3ff;
    constexpr unsigned green = 0x80ed88, yellow = 0xffd361, blue = 0x70bcff;
    const auto center = [&](const wchar_t* text, float x, float y, float size, unsigned color) {
        Text(text,{x-51,y-size,x+51,y+size},size,color,true,DWRITE_TEXT_ALIGNMENT_CENTER);
    };
    // Trigger stack and bumpers sit behind the curved shell.
    for (float side : {-1.f,1.f}) {
        const bool left = side < 0;
        const float x = 440+side*120;
        const unsigned bumper = left && stats_.active ? 0x677c90 : frost;
        Box({x-28,122,x+28,180},16,0x19354b,1);
        Box({x-28,122,x+28,180},16,rim,1,true);
        center(left ? L"LT" : L"RT",x,141,18,frost);
        Box({x-44,161,x+44,207},18,ink,1);
        Box({x-42,164,x+42,204},15,0x203a50,1);
        Box({x-42,164,x+42,204},15,rim,1,true);
        center(left ? L"LB" : L"RB",x,178,17,bumper);
    }

    ComPtr<ID2D1PathGeometry> shell;
    ComPtr<ID2D1GeometrySink> edge;
    CheckHr(d2d_->CreatePathGeometry(&shell),"Create controller outline");
    CheckHr(shell->Open(&edge),"Open controller outline");
    edge->BeginFigure({330,191},D2D1_FIGURE_BEGIN_FILLED);
    edge->AddBezier(D2D1::BezierSegment({367,191},{377,201},{395,201}));
    edge->AddLine({485,201});
    edge->AddBezier(D2D1::BezierSegment({503,201},{513,191},{550,191}));
    edge->AddBezier(D2D1::BezierSegment({605,191},{629,216},{641,269}));
    edge->AddBezier(D2D1::BezierSegment({658,337},{682,425},{652,457}));
    edge->AddBezier(D2D1::BezierSegment({627,481},{602,463},{585,440}));
    edge->AddLine({548,397});
    edge->AddBezier(D2D1::BezierSegment({540,388},{526,380},{507,380}));
    edge->AddLine({373,380});
    edge->AddBezier(D2D1::BezierSegment({354,380},{340,388},{332,397}));
    edge->AddLine({295,440});
    edge->AddBezier(D2D1::BezierSegment({278,463},{253,481},{228,457}));
    edge->AddBezier(D2D1::BezierSegment({198,425},{222,337},{239,269}));
    edge->AddBezier(D2D1::BezierSegment({251,216},{275,191},{330,191}));
    edge->EndFigure(D2D1_FIGURE_END_CLOSED);
    CheckHr(edge->Close(),"Close controller outline");
    brush_->SetColor(Color(0x192d44));
    target_->FillGeometry(shell.Get(),brush_.Get());
    brush_->SetColor(Color(rim));
    target_->DrawGeometry(shell.Get(),brush_.Get(),2);

    // Recessed face, textured grips and the two centre buttons.
    for (float side : {-1.f,1.f}) {
        for (int i=0; i<11; ++i) {
            for (int j=0; j<6; ++j) {
                const float x = 440 + side*(144 + i*2.5f + j*8);
                Disc(x,352 + i*8.f,1.25f,rim,.26f);
            }
        }
        Disc(440+side*130,271,65,ink,.44f);
        const float x = 440+side*38;
        Disc(x,272,16,ink,1);
        Disc(x,272,14,0x2b4459,1);
        if (side < 0) {
            Box({x-7,266,x+3,274},1,frost,.95f,true);
            Box({x-3,270,x+7,278},1,0x2b4459,1);
            Box({x-3,270,x+7,278},1,frost,.95f,true);
        } else {
            for (float y : {267.f,272.f,277.f}) Line(x-7,y,x+7,y,frost,1,1.6f);
        }
    }
    Disc(440,232,19,ink,1);
    for (int i=0; i<3; ++i)
        Line(429+i*7.f,238,437+i*7.f,225,i==2 ? frost : Gold,1,4);

    const auto stick = [&](float x, float y, const wchar_t* label) {
        Disc(x,y,38,ink,1);
        Disc(x,y,35,0x386075,1);
        Disc(x,y+1,32,0x0c1a2a,1);
        Disc(x,y-2,29,Aqua,1);
        Disc(x,y-2,27,0x183148,1);
        Disc(x,y-2,21,0x23415a,1);
        center(label,x,y-2,17,frost);
    };
    stick(310,271,L"LS");
    stick(505,343,L"RS");
    Disc(375,343,37,ink,1);
    Disc(375,343,34,0x2c465a,1);
    Box({365,313,385,373},4,0x7395a9,1);
    Box({345,333,405,353},4,0x7395a9,1);
    for (float d : {-1.f,1.f}) {
        Line(375+22*d,337,375+27*d,343,ink,1,2);
        Line(375+22*d,349,375+27*d,343,ink,1,2);
        Line(369,343+22*d,375,343+27*d,ink,1,2);
        Line(381,343+22*d,375,343+27*d,ink,1,2);
    }
    const auto face = [&](const wchar_t* key, float x, float y, unsigned color) {
        Disc(x,y+1,20,ink,1);
        Disc(x,y,16,color,1);
        center(key,x,y-1,20,ink);
    };
    face(L"Y",570,234,yellow);
    face(L"X",533,271,blue);
    face(L"B",607,271,0xff8279);
    face(L"A",570,308,green);

    // Leads run out to two fixed gutters. Keep all labels off the shell.
    const auto lead = [&](float x, float y, float endY, unsigned color=Aqua, float drop=0) {
        const float dir = x < 440 ? -1.f : 1.f;
        const float end = 440+dir*253;
        const float bend = x+dir*std::abs(endY-y-drop);
        if (drop) Line(x,y,x,y+drop,color,.85f,1.75f);
        Line(x,y+drop,bend,endY,color,.85f,1.75f);
        Line(bend,endY,end,endY,color,.85f,1.75f);
        Disc(x,y,3.3f,color,1);
    };
    const auto label = [&](bool left, float y, const wchar_t* text) {
        Text(text,{left ? 23.f : 709.f,y-20,left ? 171.f : 857.f,y+20},
             22,Ivory,true,left ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    };
    lead(291,141,141); label(true,141,L"刹车");
    lead(589,141,141); label(false,141,L"油门");
    if (!stats_.active) {
        lead(277,179,187); label(true,187,L"切换街区");
    }
    lead(603,179,187); label(false,187,L"增压");
    lead(590,234,234,yellow); label(false,234,L"切换视角");
    lead(590,308,295,green); label(false,295,L"增压");
    lead(533,292,342,blue,14); label(false,342,stats_.active ? L"复位  +2 秒" : L"回到起点");

    // Vector arrows keep stick axes and D-pad directions readable at 720p.
    const auto arrow = [&](float x, float y, bool vertical, int direction=0) {
        const float dx = vertical ? 0.f : 1.f, dy = vertical ? 1.f : 0.f;
        Line(x-dx*11,y-dy*11,x+dx*11,y+dy*11,Aqua,1,2);
        for (float side : {-1.f,1.f}) {
            if (side*direction < 0) continue;
            Line(x+side*dx*11,y+side*dy*11,x+side*dx*5+dy*6,y+side*dy*5+dx*6,Aqua,1,2);
            Line(x+side*dx*11,y+side*dy*11,x+side*dx*5-dy*6,y+side*dy*5-dx*6,Aqua,1,2);
        }
    };
    const auto axis = [&](float x, float y, bool vertical, const wchar_t* action) {
        arrow(x,y,vertical);
        Text(action,{x+25,y-20,x+98,y+20},22,Ivory,true);
    };
    lead(272,271,271);
    axis(96,252,false,L"转向");
    axis(96,290,true,L"俯仰");
    lead(534,369,412);
    axis(721,393,false,L"平移");
    axis(721,431,true,L"升降");

    lead(338,343,391);
    const auto direction = [&](float y, int vertical, const wchar_t* action) {
        arrow(53,y,vertical != 0,vertical);
        Text(action,{78,y-20,178,y+20},21,Ivory,true);
    };
    if (stats_.active) direction(355,-1,L"最佳航迹");
    direction(stats_.active ? 391.f : 373.f,1,L"切换仪表");
    direction(stats_.active ? 427.f : 409.f,0,L"调整时刻");
    for (float d : {-1.f,1.f}) {
        const float x = 440+d*38, mid = 440+d*17, out = 440+d*53;
        Disc(x,290,3,Aqua,1);
        Line(x,290,mid,311,Aqua,.85f,1.75f);
        Line(mid,311,mid,391,Aqua,.85f,1.75f);
        Line(mid,391,out,427,Aqua,.85f,1.75f);
        center(d<0 ? L"摄影" : L"暂停",out,452,21,Ivory);
    }
}
