#ifndef NIGHTLINE_TRAFFIC
#define NIGHTLINE_TRAFFIC

// BuildTraffic emits slots, not transforms. Every line is bidirectional:
// even lanes head north/east, odd lanes head south/west. Follow local +Z.
float2 TransitAxis(int route) {
    if(route==93) return normalize(float2(645,-42));
    if(route==94) return normalize(float2(371,32));
    bool north=route<30 || route==96 || route==97 || (route>=98 && route<=100) ||
               (route>=103 && route<=116) || route==123 || route==124 ||
               (route>=128 && route<=131) || (route>=140 && route<=144);
    return north ? float2(0,1):float2(1,0);
}
float3 TaxiNormal(float3 n,float2 laneData) {
    int lane=int(laneData.y);
    float2 z=TransitAxis(lane/2)*((lane&1)==0?1:-1);
    return float3(n.x*z.y+n.z*z.x,n.y,n.z*z.y-n.x*z.x);
}

// Green waves: a northbound block takes as long to clear as an eastbound
// block. Their arrivals are separated by half a block, with a small timing
// spread per lane. The same phase drives road lighting and the meshes.
float StreetTime(float t,int route,float s) {
    float delay=frac(route*.618034+.274*s)-.5;
    return t*.15384615+.076*delay+.012*sin(.88*t+route*.811+s);
}

// Opposing avenues meet different phases of the signal. Busy approaches
// fit a lightly staggered second driver in each wave, with 12..27 m gaps
// on the straight and 12..15 m on the approach to a junction.
float StreetGap(int route,float slot,float s,float pulse) {
    float r=frac((slot*37+route*17+(s>0?13:57))/101.);
    float clear=smoothstep(.16,.42,abs(frac(pulse+.5)-.5));
    return min(6+7.5*r,7.5+6*clear);
}

void Street(int route,out float2 mid,out float count,out float spacing,out float phase) {
    if(route==140 || route==141) {
        mid=float2(0,1050); count=10; spacing=100;
        phase=route==140?0.0:.239;
    } else if(route<30) {
        float column=route<15 ? route-16 : route-14;
        mid=float2((column+.5)*91,0);
        count=30;
        spacing=100;
        phase=0;
    } else {
        int row=(route-30)/2-15;
        float side=((route-30)&1)==0?-1:1;
        // The beacon's 170m plinth and the stepped hotel lots shorten
        // the two east-west avenues on its north side.
        count=(row==4 || row==5) ? (side>0?11:15):16;
        mid=float2(side*(16.5-.5*count)*91,100*row);
        spacing=91;
        phase=count==16?.5:0;
    }
}

float LaneBend(float along,float pier) {
    return 1-smoothstep(9,38,abs(along-pier));
}
float StreetOffset(int route,float along,float s) {
    // Allow clearance for the splayed flyover footings. Offset in road
    // space, so +s is always the lane on the driver's right.
    if(route==140 || route==141) return s*(route==140?5.52:11.53);
    float lane=2.85*s;
    if(route==14) return lane+1.53*s*LaneBend(along,-784)
        -1.83*(LaneBend(along,-519)+LaneBend(along,44));
    if(route==16) return lane+(1.7*s-.43)*LaneBend(along,-542)+.98*LaneBend(along,800);
    if(route==19) return lane+(4.11-1.55*s)*(1-smoothstep(212,270,abs(along+118)))
        +(1.91*s-.7)*LaneBend(along,228);
    if(route==21) return lane+.92*s*LaneBend(along,800);
    if(route>=42 && route<=58 && (route&1)==0)
        return lane+3.29*LaneBend(along,-504);
    if(route==53) return lane+2.41*LaneBend(along,544);
    if(route==57) return lane+(1.51*s-1.32)*LaneBend(along,77);
    if(route==63) {
        float pier=1-smoothstep(53,87,abs(along-540));
        return lane+(5.85-1.18*s)*pier;
    }
    if(route==76 || route==77) return 4.43*s;
    return lane;
}

void DeckPath(int route,out float2 centre,out float len,out float width,out float height) {
    float2 a,b;
    width=3;
    height=19;
    if(route==92) { a=float2(-61,-784); b=float2(61,-784); }
    else if(route==93) { a=float2(-60,-523.656); b=float2(406,-554); height=18; width=4; }
    else if(route==94) { a=float2(-64,-210.736); b=float2(64,-199.695); }
    else if(route==95) { a=float2(-59,271); b=float2(459,271); height=29; width=3.8; }
    else if(route==96) { a=float2(544,-430); b=float2(544,187); height=18; }
    else { a=float2(-504,-930); b=float2(-504,943); height=36; width=3.45; }
    centre=(a+b)*.5;
    len=length(b-a);
}
float DeckSpeed(int lane) {
    return 17+1.52*(lane%5);
}

// South of the west viaduct brace (z=-302 m at roof height). Each
// full consist stays on the straight while passing the opposite train.
float CommuterZ(float x,float s) {
    return -300-1.72*s-5.8*(1-smoothstep(69,116,abs(x+504)));
}

float3 Taxi(float3 p,float2 laneData,float t) {
    int lane=int(laneData.y);
    int route=lane/2;
    float s=(lane&1)==0?1:-1;
    float2 forward=TransitAxis(route);
    float2 right=float2(forward.y,-forward.x);
    float2 centre;
    float height;
    float visibility;
    if(route<92 || route==140 || route==141) {
        float count,spacing,phase;
        float2 mid;
        Street(route,mid,count,spacing,phase);
        float slot=floor(laneData.x);
        float pulse=StreetTime(t,route,s)+phase;
        float gap=StreetGap(route,slot,s,pulse);
        float travel=slot+pulse+(frac(laneData.x)>.1?-gap:gap)/spacing;
        float cell=(frac(travel/count+.5)-.5)*count;
        float along=cell*spacing*s;
        centre=mid+forward*along;
        centre+=right*StreetOffset(route,dot(centre,forward),s);
        visibility=smoothstep(1,16,(.5*count-abs(cell))*spacing);
        height=5.235;
    } else {
        // Each bridge lies on its modelled deck. The air corridors have
        // staggered bands, with the outer routes following the breakwaters.
        float len;
        float width;
        if(route<98) {
            DeckPath(route,centre,len,width,height);
            height+=2.155;
        } else if(route<=100) {
            centre=float2(0,-629);
            len=1622;
            width=route==98?19.5:route==99?28:22.5;
            // Keep the high-speed link above the float crowns and below
            // the suspended maglev crossing the canal at 170 metres.
            height=route==98?39:route==99?154:84;
        } else if(route==101 || route==102) {
            centre=float2(271,route==101?284:-540);
            len=380;
            width=route==101?14:15;
            height=route==101?56:59;
        } else if(route==103 || route==104) {
            centre=float2(540,-89);
            len=610;
            width=route==103?15:21;
            height=route==103?101:33;
        } else if(route<117) {
            // Non-advertising avenues, sheltered by their tower setbacks.
            int j=route-105;
            float col=j<8?-1.5-2*j:8.5+2*(j-8);
            centre=float2(col*91,0);
            height=88+53*(j%3);
            len=2990;
            width=2.3;
        } else if(route<123) {
            int j=route-117;
            float road=j<3?-1100+400*j:300+400*(j-3);
            centre=float2(0,road);
            height=214+21*(j%3);
            len=3010;
            width=3.3;
        } else if(route<125) {
            centre=float2(route==123?-1575:1575,0);
            height=route==123?73:146;
            width=16;
            len=2970;
        } else if(route<127) {
            centre=float2(0,route==125?-1596:1596);
            height=route==125?127:176;
            width=17;
            len=3050;
        } else if(route==127) {
            // Clear the glass roof of the quay line (25.86 m), while
            // passing beneath the west viaduct soffit (34.29 m).
            centre=float2(0,-300);
            height=28.45;
            width=1.72;
            len=2980;
        } else if(route<132) {
            float avenue=route==128?-773.5:route==129?-136.5:route==130?136.5:591.5;
            centre=float2(avenue,-180);
            height=route==128?41:route==129?54:route==130?42:56;
            width=2.14;
            len=1700;
        } else if(route<135) {
            centre=float2(0,route==132?-400:route==133?-200:-100);
            height=route==132?27:route==133?47:26;
            width=1.91;
            len=2210;
        } else if(route>=142) {
            if(route<=144) {
                centre=float2(0,1030);
                len=974;
                width=route==142?13:route==143?24:7;
                height=route==142?31:route==143?56:98;
            } else {
                // Across the north district above the transverse retail lanes.
                centre=float2(0,900+100*(route-145));
                height=66+6*(route%5);
                len=980;
                width=2.47;
            }
        } else {
            // Aerial feeder lines cross the canal at staggered heights.
            // Each terminus is centred above the intersecting street.
            const float stops[5]={-300,-200,-100,0,100};
            const float levels[5]={62,98,94,46,115};
            int k=clamp(route-135,0,4);
            centre=float2(0,stops[k]);
            height=levels[k];
            width=2.15;
            len=598;
        }
        float speed=route<98 ? DeckSpeed(lane) :
                    route==127 ? 26.5:route>127 ? 23+1.38*(lane%6):31+3.16*(lane%8);
        float u=frac(laneData.x+t*speed/len);
        centre+=s*(forward*((u-.5)*len)+right*width);
        visibility=smoothstep(1,route<98?13:24,min(u,1-u)*len);
        if(route==127) {
            // Keep the articulated bellows aligned using the middle car.
            float coach=round(((s>0?.607:.076)-frac(laneData.x*8))*(372.5/12.1));
            centre.y=CommuterZ(centre.x+s*(coach-1)*12.1,s);
        }
        if(route>=98 && route!=127) height+=.37*sin(2.13*t+laneData.x*43);
    }
    float2 offset=(p.z*forward+p.x*right)*(s*visibility);
    return float3(centre.x+offset.x,height+p.y*visibility,centre.y+offset.y);
}

// Each panel has local UVs independent of the lane. Small highlights are
// bounded to avoid single-pixel fireflies on the distant overpasses.
float3 TaxiColor(float3 tint,float intensity,float3 n,float3 v) {
    float edge=1-saturate(dot(n,v));
    float3 signs=lerp(float3(.022,.28,.61),float3(.56,.045,.15),smoothstep(-.52,.75,n.x));
    return tint*(.21+.36*saturate(n.y)+intensity)+signs*(.035+.27*edge*edge);
}
float TaxiBand(float x,float mid,float halfWidth) {
    return 1-smoothstep(.58,1,abs(x-mid)/halfWidth);
}
float TaxiPlateDigit(float2 uv,int digit) {
    // Seven segment masks, from the upper bar clockwise, then centre.
    static const uint masks[10]={63,6,91,79,102,109,125,7,127,111};
    uint mask=masks[digit%10];
    float2 a=abs(uv);
    uint h=a.y<.4?64:(uv.y>0?1:8);
    uint side=uv.x<0?(uv.y>0?32:16):(uv.y>0?2:4);
    float horizontal=(a.x<.66 && (mask&h))?max(TaxiBand(a.y,.75,.17),TaxiBand(a.y,0,.17)):0;
    float vertical=(a.y<.76 && (mask&side))?TaxiBand(a.x,.57,.22):0;
    return max(horizontal,vertical);
}
float3 VehicleFinish(float3 tint,float intensity,float3 n,float3 v,float2 data,float faceV,float3 world) {
    int panel=int(round((data.x-.23)*100));
    if(panel==0) return TaxiColor(tint,intensity,n,v);
    float2 uv=float2(data.y,faceV);
    float x=uv.x, y=uv.y;
    float2 p=uv*2-1;
    float2 a=abs(p);
    float outside=max(a.x,a.y);
    float3 black=float3(.005,.008,.018);
    float3 chrome=float3(.44,.63,.82);
    // Panel IDs follow BuildTraffic(). Non-lamp parts carry a compact
    // fleet variant; no slot, paint or window changes as a car moves.
    uint style=uint(round(intensity*128));
    uint body=style&7u, scheme=style>>3;
    bool bus=body==4u, taxi=body==3u, cargo=body==5u;
    float3 enamel=float3(.77,.78,.71);
    float3 accent=lerp(float3(.04,.83,1.23),float3(1,.41,.052),float(scheme%2u));
    float3 fleet=lerp(float3(.04,.22,.43),float3(.73,.046,.11),float(scheme%2u));
    if(panel==17 || panel==19) {
        float stripe=TaxiBand(y,.38,.17)*smoothstep(.32,.65,a.x);
        return black+.037*tint+chrome*TaxiBand(y,.76,.087)*.22+stripe*(bus?accent:tint)*.24;
    }
    if(panel==18) {
        // Twin cooling fans, inset ribs and a rubber gasket on the bus roof.
        float2 cell=float2(p.x,frac(2*y)*2-1);
        cell.x*=.88;
        float radius=length(cell);
        float grille=TaxiBand(frac(y*23),.5,.32);
        float opening=1-smoothstep(.641,.691,radius);
        float3 metal=lerp(tint,chrome,.53)*(.29+.13*x);
        float3 fan=black+chrome*(.081*grille+.35*TaxiBand(radius,.19,.07)+.27*TaxiBand(radius,.59,.024));
        return lerp(metal,fan,opening)+chrome*TaxiBand(outside,.88,.051)*.26;
    }
    if(panel==20) {
        float3 lamp=float3(2.62,1.1,.059);
        float chequer=step(.5,frac((x*6+floor(3*y))*.5));
        return lerp(lamp*(.46+.54*chequer),black,smoothstep(.79,.925,outside));
    }
    if(panel==9) {
        float r2=dot(uv,uv);
        float r=sqrt(r2);
        // Cut turbine spokes, a raised bezel, polished axle and dark rubber.
        float lobe=(x*x-y*y)/max(.001,r2);
        float spoke=smoothstep(.64,.83,abs(lobe*(4*lobe*lobe-3)));
        float bezel=TaxiBand(r,.635,.102)+.28*TaxiBand(r,.46,.055);
        float glint=saturate(.52+.35*y+.3*x);
        float3 metal=chrome*(.13+.58*glint);
        // Preserve a deep rubber lip even on the sunward side of the car.
        float3 wheel=black+metal*(bezel+.39*spoke*step(r,.56)+.66*step(r,.2))
            +float3(.071,.37,.59)*TaxiBand(r,.27,.045)+.021*TaxiBand(r,.84,.075);
        return wheel*(.42+.58*smoothstep(-1,-.31,y));
    }
    if(panel==14 || panel==15) {
        // The underside is visible when passing below a shuttle. Each
        // anti-gravity pod has a graphite recess and two light channels.
        // Face U runs bow to stern; V runs across the hull.
        float bays=panel==15?4:2;
        float2 pod=frac(uv*float2(bays,2))-.5;
        float2 d=pod*float2(2.5,1);
        float radius=length(d);
        float3 field=lerp(float3(.024,.29,.59),float3(.14,.84,1.15),abs(n.y));
        float panelBevel=TaxiBand(abs(pod.x),.47,.029)+TaxiBand(a.y,.924,.057);
        float grille=TaxiBand(frac(x*bays*12),.5,.34)*TaxiBand(a.y,.43,.28);
        float3 deck=black+chrome*(.018+.053*grille+.11*panelBevel);
        float recess=1-smoothstep(.399,.46,radius);
        float ring=TaxiBand(radius,.336,.056)+.28*TaxiBand(radius,.189,.032);
        float rim=TaxiBand(radius,.424,.028)+.67*TaxiBand(radius,.113,.041);
        float cap=1-smoothstep(.04,.1,radius);
        deck=lerp(deck,black+field*(ring+.23*cap)+chrome*rim*.4,recess);
        float run=TaxiBand(a.y,.873,.032)*smoothstep(.25,.49,abs(pod.x));
        float spine=TaxiBand(a.y,.049,.022)*(.35+.38*step(.46,frac(x*13)));
        float beacon=TaxiBand(a.y,.585,.15)*TaxiBand(a.x,.965,.04);
        return deck+field*(.91*run+.46*spine)+beacon*(x<.5?float3(2,.032,.01):chrome);
    }
    if(panel==13) return black+chrome*TaxiBand(x,.8,.13)*.045;
    if(panel==11 || panel==12) {
        float lens=1-smoothstep(.77,1,outside);
        float bars=.56+.44*smoothstep(.038,.18,abs(frac(x*4)-.5));
        if(panel==12) {
            float running=TaxiBand(y,.73-.18*x,.22)+.38*TaxiBand(y,.239,.104);
            float returnLip=TaxiBand(x,.86,.075)*TaxiBand(y,.47,.39);
            return black+tint*intensity*lens*(.115+running+.74*returnLip)*bars;
        }
        float beam=TaxiBand(y,.62,.233)*(.55+.91*TaxiBand(x,.38,.144));
        return black+tint*intensity*lens*(.16+beam+.72*TaxiBand(y,.233,.116))*bars;
    }
    float3 ray=reflect(-v,n);
    float facing=saturate(dot(v,n));
    float edge=1-facing;
    float block=(world.x-world.z)*.152+ray.x*2.4+ray.z*1.7;
    float ribbon=.5+.5*sin(block+p.x*1.15+p.y*.81);
    float signs=TaxiBand(ribbon,.22,.11)+.43*TaxiBand(ribbon,.7,.15);
    float3 hue=lerp(float3(.04,.44,.86),float3(1,.13,.22),.5+.5*cos(block*.71));
    float3 highlight=hue*(.08+.38*signs+.29*edge*edge)
        +chrome*TaxiBand(ray.y+.11*p.y,.43,.11)*.51;
    if(panel==16) {
        // LED destination strip, three route digits and separate wipers.
        float3 pane=black+highlight*(.36+.72*y)+float3(.016,.055,.084);
        float2 rider=float2((x-.73)*2.16,y-.44);
        float driver=max(1-smoothstep(.085,.124,length(rider)),
                         1-smoothstep(.16,.22,abs(rider.x)+max(0,rider.y+.23)));
        pane=lerp(pane,black,.83*driver);
        float wiper=TaxiBand(y,.091+.09*frac(2*x),.012)*step(.11,frac(2*x));
        pane=lerp(pane,black,max(wiper,TaxiBand(x,.5,.019)));
        if(y>.735) {
            float2 led=float2((x-.153)*9.36,(y-.834)*10.65);
            int digit=led.x<1?int(1+scheme/5):(led.x<2?int((scheme*3+1)%10u):int((scheme+7)%10u));
            float message=TaxiPlateDigit(float2(frac(led.x)*2-1,led.y),digit);
            if(led.x>3) {
                float2 square=abs(frac(float2(led.x*2.8,led.y*2.5))-.5);
                float holes=step(.26,frac(floor(led.x*2.8)*.37+floor(led.y*2.5)*.53));
                message=holes*(1-smoothstep(.24,.48,length(square)))*step(abs(led.y),.77);
            }
            float3 display=black+float3(2.96,1.11,.103)*message;
            pane=(x<.153 || x>.84)?black:display;
        }
        return lerp(pane,black,smoothstep(.88,.965,outside))+chrome*.34*TaxiBand(outside,.947,.025);
    }
    if(panel>=5 && panel<=8) {
        // Laminated glazing, gasket, roof rail, uprights and seat shadows.
        float3 pane=black+float3(.007,.033,.052)*(.6+y)+highlight*(.28+.5*y+.68*edge);
        float trim=TaxiBand(outside,.914,.035);
        float frame=smoothstep(.815,.918,outside);
        if(panel==5) {
            float seat=1-smoothstep(.16,.29,length(float2(a.x-.46,(y-.19)*1.32)));
            float driver=1-smoothstep(.106,.159,length(float2(p.x-.42,(y-.423)*.89)));
            pane*=1-.77*max(seat,driver);
            pane+=hue*TaxiBand(y+.063*p.x,.25,.029)*.31;
            pane+=chrome*.23*TaxiBand(y-.246*p.x,.71,.076);
            if(bus) pane+=float3(2.4,.046,.01)*TaxiBand(y,.825,.031)*TaxiBand(a.x,.025,.52);
        }
        if(panel==6) {
            float post=TaxiBand(x+(y-.5)*.047,.488,.039);
            frame=max(frame,post);
            float2 head=float2((x-.722)*2.53,y-.479);
            float profile=1-smoothstep(.116,.162,length(head));
            profile=max(profile,1-smoothstep(.15,.253,abs(head.x)+max(0,head.y+.284)));
            pane*=1-.72*profile;
            pane+=float3(.36,.56,.74)*TaxiBand(y+.45*p.x,.699,.058)*.44;
        }
        if(panel==7) {
            // The intercity cars pass near the camera. Layer cabin light
            // behind smoked glass, dark seat backs and passenger profiles.
            float bay=x*8;
            float cell=frac(bay)-.5;
            float seed=frac(floor(bay)*.643+.13+scheme*.376);
            float person=cell-.22*(seed-.5);
            float eye=.48+.097*seed;
            float head=length(float2(person,(y-eye)*1.48));
            float back=abs(person)+max(0,y-eye+.18)*.93;
            float rider=1-smoothstep(.116,.15,head);
            rider=max(rider,1-smoothstep(.211,.272,back));
            rider*=step(.21,seed);
            float seat=1-smoothstep(.01,.067,max(abs(cell)-.25,y-.28));
            float3 cabin=lerp(float3(.028,.091,.154),tint*.48,smoothstep(.26,.9,y));
            cabin+=float3(.79,.45,.21)*TaxiBand(y,.819,.037);
            cabin=lerp(cabin,float3(.004,.014,.032),max(seat,rider)*.93);
            // Compressed ribbons of moving storefront and tower lights.
            float image=.21*dot(world.xz,n.zx)+2.65*ray.x+1.9*ray.z+.28*p.y;
            float2 facade=frac(float2(image,.37*world.y+ray.y*1.75));
            float glazing=TaxiBand(facade.x,.54,.42)*TaxiBand(facade.y,.43,.29);
            float trace=TaxiBand(facade.x,.113,.054)+.49*TaxiBand(facade.y,.789,.048);
            float3 reflected=lerp(float3(.025,.46,.95),float3(1,.04,.28),frac(floor(image)*.311));
            pane=cabin*.73+highlight*.24+reflected*(.12*glazing+.59*trace)*(.56+.53*edge);
            pane+=float3(.04,.32,.49)*TaxiBand(y,.184,.026);
            // Warm standing rails in the two entry bays and rubber seals.
            if(abs(x-.518)<.066 || abs(x-.867)<.074) {
                pane=lerp(pane,float3(.046,.098,.141)+highlight*.46,.59);
                pane+=float3(.86,.39,.103)*TaxiBand(abs(cell),.298,.038);
                pane=lerp(pane,black,TaxiBand(cell,0,.067));
            }
            frame=max(frame,TaxiBand(frac(bay+.5),.50,.077));
            trim=max(trim,TaxiBand(frac(bay+.5),.566,.016)*.73);
        }
        if(panel==8 && x<.76) {
            float folds=.48+.24*frac(x*21)+.22*step(.72,y);
            pane=tint*folds+chrome*TaxiBand(y,.72,.056)+hue*.093;
            frame=max(frame,TaxiBand(x,.735,.026));
        }
        return lerp(pane,black,frame)+chrome*trim*.39;
    }
    // Thin polished shoulders catch strips of light as each panel
    // rolls under a shop. The rocker is dark and the upper body glossy.
    float skim=TaxiBand(y+.046*a.x,.88,.069);
    float braid=TaxiBand(ribbon,.632,.053);
    float3 base=tint;
    if(panel==3 || panel==1 || panel==2) {
        if(bus) {
            float band=.46+.264*smoothstep(.112,.348,x)-.18*smoothstep(.63,.84,x);
            base=lerp(tint,enamel,smoothstep(band-.03,band+.03,y));
            base+=.28*accent*TaxiBand(y,band-.121,.039);
        } else if(taxi) {
            float check=step(.5,frac((x*25+floor(y*10))*.5));
            base=lerp(tint,black,step(.51,y)*step(y,.69)*check);
        } else if(scheme%3u==1u) {
            base=lerp(tint,black,1-smoothstep(.348,.371,y));
        }
    }
    float3 paint=base*(.117+.31*saturate(n.y)+.222*y+.068*ribbon);
    paint+=highlight*(.11+.25*y+.48*edge*edge);
    paint+=chrome*(.19*skim+.13*braid)*(.38+.62*y);
    paint*=1-.48*smoothstep(.79,1,a.x);
    if(panel==1 || panel==2) {
        // Recessed registration and bumper, louvres and corner markers.
        float vent=step(.25,y)*step(y,.73)*step(a.x,.87-.13*y);
        float3 grille=black+chrome*TaxiBand(frac(y*10),.5,.17)*.17;
        paint=lerp(paint,grille,vent);
        paint*=.18+.82*smoothstep(.11,.27,y);
        paint+=chrome*TaxiBand(y,.217,.044)*.59;
        if(a.x<.303 && abs(y-.48)<.159) {
            float2 plate=float2(p.x/.293,(y-.48)/.147);
            int serial=int(dot(tint,float3(751,311,999)));
            float slot=(plate.x+.85)*2.93;
            int glyph=(serial+7*int(abs(slot)))%10;
            float ink=TaxiPlateDigit(float2(frac(slot)*2-1,plate.y*1.18),glyph);
            float3 plateColor=panel==1?float3(.95,.59,.116):float3(.36,.77,1);
            paint=lerp(plateColor,black,max(ink,smoothstep(.88,1,max(abs(plate.x),abs(plate.y)))));
        }
        float connected=(panel==1 && (scheme%2u==1u || bus))?.01:.324;
        float whisker=TaxiBand(y,.848-.048*a.x,.063)*smoothstep(connected-.09,connected+.12,a.x);
        float marker=TaxiBand(y,.48,.071)*TaxiBand(a.x,.91,.067);
        float3 lens=panel==1?float3(3.7,.01,.005):float3(.92,2.13,2.66);
        return paint+lens*(whisker+.8*marker);
    }
    if(panel==3) {
        if(bus) {
            float door=min(abs(x-.518),abs(x-.867));
            float skirt=1-smoothstep(.22,.34,y);
            float seal=1-smoothstep(.061,.071,door);
            float glass=(1-smoothstep(.043,.051,door))*smoothstep(.28,.37,y)*smoothstep(.003,.011,door);
            paint=lerp(paint,black+chrome*.129*glass,seal);
            paint*=1-.76*skirt;
            float edgeLight=TaxiBand(door,.055,.006)+.8*TaxiBand(door,.01,.007);
            float marker=TaxiBand(y,.28,.052)*(TaxiBand(x,.013,.014)+TaxiBand(x,.965,.013));
            float fleetId=0;
            if(x>.221 && x<.311)
                fleetId=TaxiPlateDigit(float2(frac((x-.221)*33.333)*2-1,(y-.44)*4.3),int((scheme+uint(floor(x*33.333)))%10u));
            return paint+accent*(.22*edgeLight+.24*fleetId)+float3(1.86,.46,.018)*marker;
        }
        float seam=TaxiBand(x,.462,.008)+TaxiBand(x,.74,.009)+TaxiBand(x,.22,.009);
        paint*=1-.77*saturate(seam);
        paint*=.13+.87*smoothstep(.18,.34,y);
        float handle=TaxiBand(y,.718,.05)*(TaxiBand(x,.276,.04)+TaxiBand(x,.51,.039));
        return paint+chrome*(handle+.38*TaxiBand(y,.87,.034))
            +hue*TaxiBand(y,.24,.053)*.46;
    }
    if(panel==4) {
        float groove=TaxiBand(a.x-.12*a.y,.57,.059);
        return paint*(1-.41*groove)+chrome*.18*TaxiBand(a.x,.87,.082);
    }
    float rail=TaxiBand(a.x,.87,.077);
    float sunroof=1-smoothstep(.74,.85,max(a.x,a.y*1.42));
    if(bus || cargo) return lerp(paint,chrome*.36,.39)+chrome*.32*rail;
    if(body==1u || scheme%4u==1u) sunroof=1-smoothstep(.76,.934,outside);
    if(body==2u) paint=lerp(paint,fleet*.23,TaxiBand(a.x,.544,.11));
    return lerp(paint,highlight*.44+black,sunroof)+chrome*.23*rail;
}

float3 TaxiColor(float3 tint,float intensity,float3 n,float3 v,float2 data,float faceV,float3 world) {
    float3 c=VehicleFinish(tint,intensity,n,v,data,faceV,world);
    float3 gap=world-witchPos;
    if(gap.y<0 && gap.y> -15 && dot(gap.xz,gap.xz)<87 && world.y<14 && intensity<=1) {
        // The same projected hull footprint as the road shader, repeated
        // on vehicle roofs. A short reflection from each engine travels
        // over the glazing as the pilot overtakes a lower lane.
        float2 d=float2(dot(gap.xz,witchHeadRight.xz),dot(gap.xz,witchHeadForward.xz));
        float2 fuselage=(d+float2(.12,.15)*gap.y)/float2(3.22,4.20);
        float2 wing=(d+float2(0,1.52))/float2(5.4,1.6);
        float shape=max(exp2(-dot(fuselage,fuselage)),exp2(-dot(wing,wing)));
        float under=(1-smoothstep(2,15,-gap.y))*(.45+.55*saturate(n.y));
        float2 jets=(float2(abs(d.x),d.y)-float2(1.54,-3.67))/float2(.92,1.68);
        float fire=exp2(-dot(jets,jets))*(.41+hudParams.w);
        c*=1-.61*shape*under;
        c+=float3(.015,.17,.33)*under*fire;
    }
    return c;
}

// Recover the exact wheelbase and width from the same stable seed used
// by BuildTraffic. Avoid one shadow caster and one light per headlamp.
uint TrafficSeed(int lane,int index,bool follow) {
    uint seed=uint(lane+29)*0x85ebca6bu ^ uint(index+103+(follow?137:0))*0x9e3779b9u;
    seed^=seed>>16;
    seed*=0x7feb352du;
    return seed^(seed>>15);
}
// A lamp reflected in wet pavement appears toward the eye from the axle,
// not necessarily ahead of or behind the car. Keep the sharp inner pair
// separate from the wider pool of diffuse light on the asphalt.
float3 StreetMirror(float2 local,float width,float halfLength,float lampHeight,float3 ground,
                    float2 axis,float signZ,float3 beamColour) {
    float3 eye=cameraPos-ground;
    float weather=saturate(weatherParamsA.x);
    float fade=(1-smoothstep(55,125,length(eye)))*weather;
    if(fade<.008 || eye.y<.01 || abs(local.x)>5.9 || abs(abs(local.y)-halfLength)>6.8) return 0;
    float2 view=float2(dot(eye.xz,float2(axis.y,-axis.x)),signZ*dot(eye.xz,axis));
    float radius=length(view);
    float2 dir=view/max(.01,radius);
    float stretch=lampHeight/max(eye.y,max(.64,.263*radius));
    float2 virtualPoint=local-view*stretch;
    // Noise is anchored to the road so highlights move over wet patches
    // without moving the roughness pattern along with the car.
    float2 ripple=FastFbm2Grad(ground.xz*1.86);
    float fleck=FastNoise2D(ground.xz*6.2);
    float2 d=virtualPoint-sign(virtualPoint)*float2(.69*width,halfLength);
    d+=float2(.084,.123)*ripple;
    float along=dot(d,dir);
    float side=dot(d,float2(dir.y,-dir.x));
    float spread=.31+.28*radius*stretch;
    float streak=exp2(-along*along/(spread*spread)-side*side*12.6);
    float halo=exp2(-along*along*.61-side*side*3.11);
    float facing=smoothstep(.02,.51,dir.y*sign(virtualPoint.y));
    float3 hue=virtualPoint.y>0 ? beamColour : float3(1,.019,.009);
    return hue*fade*facing*(.116*halo+.78*streak)*(.27+.84*fleck);
}

float3 RoadReflection(float x,float z,float3 wet,uint seed,bool follow,bool elevated,
                      float3 ground,float2 axis,float signZ) {
    if(abs(z)>19) return 0;
    bool bus=!follow && (seed%17==0 || (elevated && seed%9==2));
    bool truck=!bus && seed%13==3;
    float width=bus?1.24:truck?1.12:seed%4==1?1.02:.97;
    float halfLength=bus?5.72:truck?3.27:seed%4==0?2.11:seed%4==1?2.53:2.35;
    float lampHeight=bus?1.28:truck?1.077:seed%4==1?.793:.878;
    // A soft offset shadow for the chassis, and four short dark patches
    // just outside the tyre faces. Do not let wet highlights fill them.
    float2 footprint=float2(width,halfLength);
    float2 shadow=max(0,abs(float2(x,z))-footprint+float2(.031,.18));
    float2 penumbra=max(0,abs(float2(x+.14,z+.19))-footprint);
    float front=z-halfLength;
    float rear=z+halfLength;
    float wheelZ=min(abs(front+(bus?1.47:.92)),abs(rear-(bus?1.56:.81)));
    float2 patch=float2(abs(x)-width+.034,wheelZ);
    float tyre=exp2(-dot(patch,patch)*9.1);
    float ao=.77*exp2(-4.05*dot(shadow,shadow))+.21*exp2(-1.33*dot(penumbra,penumbra));
    ao=min(.984,ao+.38*tyre);
    float dx=abs(x)-.69*width;
    float cone=exp2(-.039*(front-3.43)*(front-3.43)-dx*dx*2.13/(1+.25*max(0,front)));
    float beam=cone*smoothstep(-.32,1.5,front);
    float tail=exp2(-.35*(rear+.93)*(rear+.93)-2.43*dx*dx);
    float3 hue=(seed&8u)!=0u ? float3(.47,.83,1):float3(.59,.84,.94);
    float3 light=hue*.48*beam+float3(.378,.006,.002)*tail;
    light+=StreetMirror(float2(x,z),width,halfLength,lampHeight,ground,axis,signZ,hue);
    return light*(1-.986*ao)-wet*ao;
}

// Analytic headlamp pool and contact patch. Invert the synchronized
// slot motion for the nearest car, rather than scanning the fleet.
float3 StreetPool(float2 p,float t,int route,float3 wet) {
    float2 mid;
    float count,spacing,phase;
    Street(route,mid,count,spacing,phase);
    float2 f=route<30 || route>=140?float2(0,1):float2(1,0);
    float transverse=dot(p-mid,float2(f.y,-f.x));
    float shift=StreetOffset(route,dot(p,f),0);
    float s=transverse>=shift?1:-1;
    float along=dot(p-mid,f);
    float extent=spacing*count*.5-abs(along);
    if(extent<0 || abs(transverse-shift)>(route>=140?16:6.65)) return 0;
    float x=transverse-StreetOffset(route,dot(p,f),s);
    float stride=1;
    float pulse=StreetTime(t,route,s)+phase;
    float nearSlot=s*along/spacing-pulse;
    float k=floor(nearSlot/stride+.5)*stride;
    float slot=k-floor(k/count)*count;
    float gap=StreetGap(route,slot,s,pulse);
    float z=(nearSlot-k)*spacing;
    int lane=route*2+(s<0?1:0);
    int index=int(round(slot/stride));
    float3 light=RoadReflection(x,z-gap,wet,TrafficSeed(lane,index,false),false,false,float3(p.x,4.54,p.y),f,s);
    if(gap>0) light+=RoadReflection(x,z+gap,wet,TrafficSeed(lane,index,true),true,false,float3(p.x,4.54,p.y),f,s);
    return light*smoothstep(2,20,extent);
}

// Bridges share the exact path, cruise speed and departure jitter of
// the vertex stage. Test a maximum of three slots on the nearest lane.
float3 OverpassPool(float3 p,float t,float3 wet) {
    int route=0;
    if(abs(p.y-19.46)<.11) route=p.x<480?93:96;
    else if(abs(p.y-20.46)<.11) route=p.z<-500?92:94;
    else if(abs(p.y-30.46)<.11) route=95;
    else if(abs(p.y-37.46)<.11) route=97;
    else return 0;
    float2 mid;
    float len,width,deck;
    DeckPath(route,mid,len,width,deck);
    float2 axis=TransitAxis(route);
    float across=dot(p.xz-mid,float2(axis.y,-axis.x));
    float s=across>0?1:-1;
    float x=across-s*width;
    float along=dot(p.xz-mid,axis)*s;
    if(abs(x)>4.5 || abs(along)>.5*len) return 0;
    int lane=2*route+(s<0?1:0);
    int count=route==92?5:route==93?15:route==94?6:route==95?17:route==96?19:50;
    float nearSlot=frac(.5+(along-t*DeckSpeed(lane))/len)*count;
    float3 light=0;
    [loop] for(int k=-1;k<=1;k++) {
        int i=int(floor(nearSlot))+k;
        uint seed=TrafficSeed(lane,(i+count)%count,false);
        float jitter=.18+.63*float(seed&255)/255.;
        float z=(nearSlot-i-jitter)*len/count;
        float fade=smoothstep(1,13,.5*len-abs(along-z));
        light+=RoadReflection(x,z,wet,seed,false,true,p,axis,s)*fade;
    }
    return light;
}

float3 TrafficLights(float3 p,float t,float3 wet) {
    if(abs(p.y-4.54)>.12) return max(-.985*wet,OverpassPool(p,t,wet));
    int i=int(floor(p.x/91));
    int row=int(round(p.z*.01));
    float3 c=0;
    if(i>=-16 && i<=15 && i!=-6 && (i<-1 || i>0))
        c+=StreetPool(p.xz,t,i<0?i+16:i+14,wet);
    if(p.y<5 && p.z>550 && abs(p.x)<16)
        c+=StreetPool(p.xz,t,abs(p.x)<8.44?140:141,wet);
    if(abs(row)<=15)
        c+=StreetPool(p.xz,t,30+2*(row+15)+(p.x>0?1:0),wet);
    // At 24 m above the street the train casts a broad, faint shadow.
    if(abs(p.z+300)<14 && abs(p.x)<1490) {
        [unroll] for(int direction=0;direction<2;direction++) {
            float s=direction==0?1:-1;
            float cycle=.5+(s*p.x+12.10-t*26.5)/2980;
            float z=(frac(cycle*8-(s>0?.607:.076)+.5)-.5)*372.5;
            float track=CommuterZ(p.x-s*z,s);
            float2 outside=max(0,abs(float2(p.z-track,z))-float2(1.24,17.8));
            c-=.12*wet*exp2(-.066*dot(outside,outside));
        }
    }
    return max(-.985*wet,c);
}
float3 TrafficLights(float3 p,float t) {
    return TrafficLights(p,t,0);
}
#endif
