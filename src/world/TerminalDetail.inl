    // Faceted transfer floors and equipment penthouses across the water.
    // Adjacent facets share their rolled outer edges. Keep the silhouette
    // large enough to resolve through the sea haze on the return flight.
    void straitCrown(V base,V u,V out,float w,float d,float h,float extra,int form,int lot,V tint) {
        const V top=base+Y*h;
        const V shade=lot%4==0?gold:lot%3==0?ice:tint;
        auto belt=[&](V center,float rw,float rd,float scale,int variant) {
            constexpr UV rim[]={{1,-.92f},{1,.92f},{.92f,1},{-.92f,1},
                                {-1,.92f},{-1,-.92f},{-.92f,-1},{.92f,-1}};
            constexpr float heights[]={-1.f,-.56f,.68f,1};
            constexpr float apron[]={-1.6f,1.26f,1.26f,-1.6f};
            const auto first=std::uint32_t(mesh->vertices.size());
            for(unsigned i=0;i<8;++i) {
                const float a=rim[i].x,b=rim[i].y;
                const V outward=std::abs(a)==1?u*a:out*b;
                for(unsigned j=0;j<4;++j) {
                    const V p=center+Y*(scale*heights[j])+u*(a*(rw+apron[j]))+out*(b*(rd+apron[j]));
                    const auto m=j==0?carbon:j==3?pearl:variant==1?bronze:alloy;
                    vertex(p,unit(outward+Y*(j==0?-.7f:j==3?.7f:0.f)),{float(i)*8,heights[j]*scale},m);
                    if(j==0)continue;
                    const auto k=first+i*4+j,q=first+((i+1)%8)*4+j;
                    mesh->indices.insert(mesh->indices.end(),{k-1,k,q,k-1,q,q-1});
                }
            }
            const V light=variant==0?ice:shade;
            for(float s:{-1.f,1.f}) {
                plate(center+out*(s*(rd+1.38f)),u*(-s*.911f*rw),Y*(.221f*scale),neon(light,1.67f));
                plate(center+u*(s*(rw+1.38f)),out*(s*.911f*rd),Y*(.221f*scale),neon(light,1.51f));
            }
        };
        const int floors=h>210?5:h>128?4:3;
        for(int i=0;i<floors;++i) {
            const float level=.15f+.791f*i/(floors-1);
            belt(base+Y*(h*level),w+1.22f,d+1.24f,2.25f+.64f*((lot+i)%3),(lot+2*i)%5);
        }
        // A glazed public gallery at the bottom of each banking tower.
        const V entry=base-out*(d+3.46f)+Y*(.095f*h);
        block(entry,u*(.863f*w),Y*3.7f,out*3.63f,carbon);
        plate(entry-out*3.78f,u*(.832f*w),Y*3.07f,Material{{1,.571f,.281f},.2f,.15f,1.76f,29});
        for(int i=-3;i<=3;++i)
            plate(entry+u*(.226f*i*w)-out*3.93f,u*.61f,Y*3.71f,pearl);
        // Alternating skyline types, derived solely from the existing lot.
        const V roof=form<3 ? top+u*(.13f*w)+Y*extra : form==3 ? top+Y*extra : top;
        if(form==1 || form==4) {
            const V root=roof+out*(d*.16f);
            const float h1=11+extra*.36f;
            for(float s:{-1.f,1.f}) {
                const V bottom=root+u*(s*w*.34f);
                const V tip=bottom+Y*(h1*(s<0?.83f:1.28f));
                beam(bottom,tip,w*.118f,d*.18f,alloy);
                block(tip,u*(w*.12f),Y*1.146f,out*(d*.19f),neon(shade,2.15f));
            }
            beam(root-u*(w*.34f)+Y*(.68f*h1),root+u*(w*.34f)+Y*(.98f*h1),1.06f,1.63f,bronze);
        } else if(form==3) {
            for(float s:{-1.f,1.f}) {
                const V low=top+u*(s*w*.75f)-out*(d*.63f);
                const V high=roof+u*(s*w*.11f)-out*(d*.19f);
                beam(low,high,1.317f,1.37f,pearl);
                beam(low-out*1.38f,high-out*1.38f,.566f,.61f,neon(shade,2.28f));
            }
        } else {
            const float height=8.12f+extra*.31f;
            const V cap=roof+Y*height;
            block(roof+Y*(height*.5f),u*(w*.41f),Y*(height*.5f),out*(d*.39f),glass[form]);
            belt(cap-Y*1.71f,w*.41f,d*.39f,2.58f,lot%4);
            if(lot%3==1) {
                const V apex=cap+Y*(.183f*h);
                beam(cap,apex,1.18f,1.24f,alloy);
                box(apex,{1.73f,1.72f,1.73f},neon(coral,3.35f));
            }
        }
    }

    // Ticket windows, a timetable, entry jambs and split aluminium blinds.
    // A full module fits within the existing terminal portico.
    void ticketOffice(const ShopFront& f,float half,int key,V colour) {
        const auto sky=neon(ice,1.47f);
        const auto line=neon(colour,1.71f);
        const V light=key%3?V{1,.663f,.29f}:ice;
        auto panel=[&](float x,float y,float z,float w,float h,Material m,int id=-1) {
            plate(f.at(x,y,z),f.u*w,Y*h,m,id);
        };
        panel(0,2.71f,.073f,half,2.58f,Material{light,.17f,.09f,1.46f,29});
        panel(half*.624f,2.77f,.134f,half*.242f,half*.363f,sky,64+(key*7)%16);
        panel(0,5.69f,.099f,half,.518f,carbon);
        panel(0,5.678f,.149f,1.851f,.462f,sky,16+districtTenant(key));
        for(float s:{-1.f,1.f}) {
            const float x=s*(half-.071f);
            block(f.at(x,3.12f,.106f),f.u*.114f,Y*3.04f,f.n*-.17f,alloy);
            panel(x,3.522f,.289f,.042f,2.44f,line);
            panel(s*.971f,2.11f,.192f,.102f,1.962f,bronze);
            panel(s*.181f,1.496f,.24f,.032f,.438f,pearl);
            panel(s*(half-.61f),5.639f,.172f,.35f,.063f,line);
        }
        for(int j=-1;j<=1;++j) {
            const float x=(j*.106f-.62f)*half;
            panel(x,2.451f,.158f,.043f,2.21f,alloy);
        }
        foldedTrim({f.at(-.62f*half,1.314f,.101f),f.u,f.n},.244f*half,.124f,.377f,bronze);
        foldedTrim({f.at(0,4.914f),f.u,f.n},half,.112f,.55f,alloy);
        panel(0,4.904f,.566f,half,.039f,line);
        for(int j=-1;j<=1;++j) {
            const V q=f.at(float(j)*half*.53f,4.687f,.332f);
            plate(q,f.u*.34f,f.n*.117f,neon(light,1.87f));
            panel(float(j)*half*.53f,4.751f,.444f,.34f,.061f,bronze);
        }
        routePanel({f.at(-.65f*half,3.818f,.211f),f.u,f.n},key%79+1,colour);
    }

    void platformArcade(V base,V trim) {
        for(float s:{-1.f,1.f}) {
            const V n=Z*s,u=X*(-s);
            for(int k=-2;k<=2;++k) {
                const int key=12+k+(s>0?11:0)+(base.x>210?31:0);
                const V center=base+u*(12.4f*k);
                ticketOffice({center+n*10.47f,u,n},4.79f,key,trim);
                const ShopFront gallery{center+n*10.33f,u,n};
                for(int j=-2;j<=2;++j) {
                    const float x=j*2.35f;
                    plate(gallery.at(x,12.56f,.048f),u*1.062f,Y*3.94f,
                          Material{j%2?ice:V{1,.629f,.284f},.19f,.11f,.89f,29});
                    block(gallery.at(x-1.161f,12.54f,.116f),u*.09f,Y*4.52f,n*-.147f,pearl);
                    plate(gallery.at(x,10.03f,.079f),u*1.13f,Y*.076f,bronze);
                }
                for(int j=0;j<4;++j) {
                    foldedTrim({gallery.at(0,14.81f+j*.48f),u,n},5.86f,.069f,.349f,alloy);
                }
                plate(gallery.at(0,12.18f,.269f),u*4.19f,Y*1.058f,neon(ice,1.35f),16+districtTenant(key+7));
                for(float edge:{-1.f,1.f}) {
                    const V p=gallery.at(edge*5.75f,8.03f,.207f);
                    beam(p,p+Y*8.49f,.139f,.144f,bronze);
                    plate(p+Y*4.18f+n*.16f,u*.072f,Y*4.21f,neon(trim,1.47f));
                }
            }
            // Clip-on photovoltaic slats match the ten existing vault chords.
            for(int j=0;j<5;++j) {
                const float t=j*.2f,b=t+.2f;
                const V a=base+Y*(28-9*t*t)+n*(10.5f*t);
                const V edge=base+Y*(28-9*b*b)+n*(10.5f*b);
                const V slope=(a-edge)*s;
                for(int k=0;k<6;++k) {
                    const V origin=(a+edge)*.5f+X*((k-2.5f)*(32.f/3.f))+Y*.095f;
                    plate(origin,X*4.67f,slope*.438f,k%3==2?glass[1]:alloy);
                    for(int rib=-2;rib<=2;++rib)
                        plate(origin+X*(1.85f*rib)+Y*.052f,X*.052f,slope*.437f,pearl);
                    plate(origin+slope*.418f+Y*.074f,X*4.621f,slope*.019f,
                          (j+k)%3?bronze:neon(trim*.66f,1.44f));
                }
            }
        }
    }

    void concourseGallery(float x,float h,V hue,bool round) {
        const V station{x,4.5f,-451};
        const V bridge{x,h+.25f,-524};
        for(float s:{-1.f,1.f}) {
            const V n=X*s,u=Z*s;
            for(int k=0;k<10;++k) {
                const V p=bridge+u*((k-4.5f)*8.9f);
                const V frame=p+n*6.023f;
                plate(frame,u*4.303f,Y*2.92f,Material{k%3?ice:V{1,.61f,.28f},.18f,.17f,.917f,29});
                for(int j=-2;j<=2;++j)
                    block(frame+u*(1.74f*j)+n*.078f,u*.076f,Y*3.066f,n*-.111f,alloy);
                for(float t:{-1.f,1.f}) {
                    foldedTrim({frame+Y*(t*2.18f),u,n},4.39f,.074f,.258f,bronze);
                    plate(frame+Y*(t*2.23f)+n*.282f,u*4.328f,Y*.039f,neon(hue*.61f,1.33f));
                }
                const V top=p+Y*3.994f+n*2.97f;
                plate(top,X*2.551f,Z*4.18f,glass[1]);
                for(int j=-3;j<=3;++j)
                    box(top+Z*(1.141f*j)+Y*.061f,{2.64f,.067f,.063f},j==0?pearl:alloy);
            }
            for(int k=-2;k<=2;++k) {
                const V base=V{x,4.5f,-578}+X*(k*8.34f);
                ticketOffice({base+Z*(s*11.03f),X*(-s),Z*s},4.01f,k+35+(s<0?9:0),hue);
                for(int j=0;j<4;++j) {
                    const V sill=base+Z*(s*10.05f)+Y*(11.81f+float(j)*(h-15.f)*.25f);
                    const V front=Z*s,across=X*(-s);
                    foldedTrim({sill,across,front},4.138f,.148f,.52f,pearl);
                    plate(sill+front*.54f,across*4.116f,Y*.059f,neon(hue,1.74f));
                    for(int post=-2;post<=2;++post)
                        plate(sill+across*(post*1.72f)+Y*1.92f+front*.108f,across*.069f,Y*1.91f,alloy);
                }
            }
        }
        // Follow the actual polygon edges of the transfer hall. Each side
        // gets a shop concourse below and a recessed departure lounge above.
        const int sides=round?24:8;
        constexpr UV bevel[]={{-.77f,-1},{.77f,-1},{1,-.77f},{1,.77f},{.77f,1},{-.77f,1},{-1,.77f},{-1,-.77f}};
        auto point=[&](int i,float w,float d) {
            const float a=XM_2PI*i/sides;
            const UV v=round?UV{std::cos(a),std::sin(a)}:bevel[i%sides];
            return station+X*(v.x*w)+Z*(v.y*d);
        };
        for(int i=0;i<sides;++i) {
            const V a=point(i,33,36),b=point(i+1,33,36);
            const V u=unit(b-a),n=cross(Y,u);
            const int cells=std::max(1,int(norm(b-a)/8.f));
            const float w=.5f*norm(b-a)/cells;
            for(int j=0;j<cells;++j) {
                const V p=a+u*((2*j+1)*w)+n*.032f;
                ticketOffice({p,u,n},w-.121f,3*i+5*j+(round?0:27),hue);
                plate(p+Y*8.03f,u*(w-.142f),Y*1.312f,Material{ice,.181f,.133f,.933f,29});
                plate(p+Y*8.98f+n*.059f,u*(w-.142f),Y*.065f,neon(hue,1.58f));
            }
            const V sa=point(i,27,30),sb=point(i+1,27,30),axis=unit(sb-sa),normal=cross(Y,axis);
            const float width=norm(sb-sa)*.5f;
            for(int j=0;j<4;++j) {
                const V p=(sa+sb)*.5f+Y*(11.71f+(h-13.9f)*j/3.f)+normal*.025f;
                foldedTrim({p,axis,normal},width,.134f,.714f,alloy);
                plate(p+normal*.733f,axis*width,Y*.059f,j%2?bronze:neon(hue,1.34f));
            }
        }
    }
