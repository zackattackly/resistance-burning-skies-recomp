/* Second fires' crosshairs, drawn as lines (Dec 22, the user: "neat lines", instead of the game's leftover HUD symbols; also the carbine launcher's, which was a blurry
   picture). Included by render.c. The game draws a symbol while a second fire aims; dodraw leaves the known ones out and notes them here (spec_note), and
   spec_draw draws the line version at the middle of the screen, over the finished picture. Sizes are in game pixels (960 wide), line width whole screen pixels.
   Kinds: 1 brackets 72fb24c3, 2 bullseye a69c117d, 3 honeycomb 3b7592a4, 4 arrow 3f61db90, 5 quartered ring 5d8bb2fc, 6 spikes 967ddfe3, 7 carbine shell 180af7de, 8 the S.W.A.R.M.'s four dots bc022050 (3 = the Auger, the user).
   oldspecialcross.txt = the symbols and the launcher picture as before. spectest.txt N = always draw kind N (test aid). */
static volatile u32 spec_kind; static volatile u64 spec_t;
static int spec_old(void) { static int o = -1; if (o < 0) o = exists("oldspecialcross.txt"); return o; }
static u32 spec_of(u32 h) { return h == 0x72FB24C3u ? 1 : h == 0xA69C117Du ? 2 : h == 0x3B7592A4u ? 3 : h == 0x3F61DB90u ? 4 : h == 0x5D8BB2FCu ? 5 : h == 0x967DDFE3u ? 6 : h == 0x180AF7DEu ? 7 : h == 0xBC022050u ? 8 : 0; }
/* only these guns (the user, Dec 22): the Auger (0), Bullseye (2), Hunter (4), S.W.A.R.M. (6), Sixeye (8); the carbine's launcher by its shell symbol */
static int spec_gun(u32 h) { extern volatile s32 in_weapon; s32 g = in_weapon; return !spec_old() && h && h != 0xBA92E979u && (h == 0x180AF7DEu || g == 0 || g == 2 || g == 4 || g == 6 || g == 8); }      /* ba92e979 = the objective marker */
static void spec_note(u32 h) { extern volatile s32 in_weapon; static u32 seen; u32 k = spec_of(h); if (!k) k = in_weapon == 2 ? 2 : in_weapon == 6 ? 8 : in_weapon == 8 ? 5 : in_weapon == 0 ? 3 : 1;      /* a symbol not seen before: one per gun */
    spec_kind = k; spec_t = now_us(); if (!(seen >> k & 1)) seen |= 1u << k, lg("[spec] symbol %08x (gun %d) drawn as line crosshair %u", h, in_weapon, k); }
static const char spec_fs[] =
    "#version 450 core\n"
    "layout(location=0) uniform vec4 U;layout(location=0) in vec2 p;layout(location=0) out vec4 c;\n"      /* U: kind, screen pixels per game pixel, line width, half size (screen pixels) */
    "float W,K;\n"
    "float box(vec2 q,vec2 a,vec2 b){vec2 m=round(a*K),n=round(b*K);vec2 d=abs(q-(m+n)*.5)-abs(n-m)*.5-(abs(n.x-m.x)<.5?vec2(W*.5,0):vec2(0,W*.5));return length(max(d,0.))+min(max(d.x,d.y),0.);}\n"      /* a straight line, on whole pixels */
    "float seg(vec2 q,vec2 a,vec2 b){a*=K;b*=K;vec2 e=b-a,f=q-a;return length(f-e*clamp(dot(f,e)/dot(e,e),0.,1.))-W*.5;}\n"
    "float ring(vec2 q,float r){return abs(length(q)-r*K)-W*.5;}\n"
    "float hex(vec2 q,float r){r*=K;q=abs(q.yx);vec2 k=vec2(-.8660254,.5);q-=2.*min(dot(k,q),0.)*k;q-=vec2(clamp(q.x,-.57735*r,.57735*r),r);return abs(length(q)*sign(q.y))-W*.5;}\n"
    "vec2 rot(vec2 q,float a){float s=sin(a),o=cos(a);return vec2(o*q.x-s*q.y,s*q.x+o*q.y);}\n"
    "float cross4(vec2 q,float a,float b){q=abs(q);return min(box(q,vec2(a,0),vec2(b,0)),box(q,vec2(0,a),vec2(0,b)));}\n"
    "void main(){int k=int(U.x+.5);K=U.y;W=U.z;vec2 q=p*U.w;float d=length(q)-W*.8;\n"
    "if(k==1){for(int i=0;i<3;i++){vec2 r=rot(q,float(i)*2.0943951);r.x=abs(r.x);d=min(d,min(seg(r,vec2(0,-25),vec2(6.5,-25)),seg(r,vec2(6.5,-25),vec2(14.5,-11.1))));}}\n"
    "else if(k==2){d=min(d,min(ring(q,20.),cross4(q,20.,28.)));d=min(d,ring(q,8.));}\n"
    "else if(k==3){d=min(d,hex(q,7.5));for(int i=0;i<6;i++){float a=float(i)*1.0471976;d=min(d,hex(q-vec2(cos(a),sin(a))*18.5*K,7.5));}}\n"
    "else if(k==4){vec2 r=rot(q,.7853982);r=vec2(abs(r.x),r.y);float g=max(ring(q,20.),6.5*K-r.x);d=min(d,g);\n"      /* r.y points up-right */
    "d=min(d,min(seg(r,vec2(0,11),vec2(0,31)),seg(r,vec2(0,31),vec2(6,24))));d=min(d,seg(r,vec2(0,-11),vec2(0,-25)));d=min(d,min(seg(r,vec2(0,-25),vec2(4.5,-29.5)),seg(r,vec2(0,-20),vec2(4.5,-24.5))));}\n"
    "else if(k==5){vec2 a=abs(q);d=min(d,max(ring(q,20.),5.*K-min(a.x,a.y)));d=min(d,cross4(q,11.,28.));}\n"
    "else if(k==6){for(int i=0;i<4;i++){vec2 r=rot(q,float(i)*1.5707963);r.x=abs(r.x);d=min(d,min(seg(r,vec2(0,28),vec2(5.5,20)),seg(r,vec2(5.5,20),vec2(5.5,14))));r=rot(q,(float(i)+.5)*1.5707963);d=min(d,seg(r,vec2(0,15),vec2(0,23)));}}\n"
    "else if(k==7){d=min(d,min(box(vec2(abs(q.x),q.y),vec2(20,0),vec2(44,0)),box(q,vec2(0,20),vec2(0,44))));d=min(d,box(q,vec2(0,-23),vec2(0,-91)));for(int i=0;i<6;i++){float y=-23.-11.5*float(i),h=21.-3.5*float(i);d=min(d,box(q,vec2(-h,y),vec2(h,y)));}}\n"
    "else if(k==8){d=min(d,ring(abs(q)-vec2(13.*K),9.));}\n"
    "float fill=clamp(.5-d,0.,1.),edge=clamp(.5+K*.6-d,0.,1.)*.55,a=fill+(1.-fill)*edge;if(a<=0.)discard;c=vec4(vec3(fill/a),a*.92);}\n";      /* white with a thin dark edge */
static void spec_draw(s32 vx, s32 vy, s32 pw, s32 ph, s32 H) {
    static int test = -1; if (test < 0) test = (int)number("spectest.txt"); u64 t = spec_t; u32 kind = spec_kind; if (test > 0) kind = (u32)test; else if (!t || now_us() - t > 120000) return;
    static u32 vs, fs, pipe, vao; if (!vs) {
        vs = mk(0x8B31, "#version 450 core\nout gl_PerVertex{vec4 gl_Position;};layout(location=0) out vec2 p;void main(){vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1);p=q*2-1;gl_Position=vec4(p,0,1);p.y=-p.y;}");
        fs = mk(0x8B30, spec_fs); glGenProgramPipelines(1, &pipe); glUseProgramStages(pipe, 1, vs); glUseProgramStages(pipe, 2, fs); glGenVertexArrays(1, &vao); }
    /* glClipControl(UPPER_LEFT) turns the picture over: p.y is turned back in the vertex shader (the launcher came out upside down) */
    float k = pw / 960.0f; s32 w = (s32)(1.5f * k + 0.5f); if (w < 1) w = 1; s32 half = (s32)((kind == 7 ? 98 : 40) * k), sz = half * 2 + (w & 1);      /* an odd width is centred on a pixel: sharp edges */
    float u[4] = { (float)kind, k, (float)w, sz / 2.0f }; glProgramUniform4fv(fs, 0, 1, u);
    glBindFramebuffer(0x8D40, 0); glViewport(vx + pw / 2 - half, H - (vy + ph / 2) - half, sz, sz); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0C11); glDisable(0x0B44); glColorMask(1, 1, 1, 1); glEnable(0x0BE2); glBlendEquationSeparate(0x8006, 0x8006); glBlendFuncSeparate(0x0302, 0x0303, 1, 0x0303);
    glBindProgramPipeline(pipe); glBindVertexArray(vao); glDrawArrays(5, 0, 4); glDisable(0x0BE2);
}
