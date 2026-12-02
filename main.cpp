#include <SDL.h>
#include <cmath>
#include <cstdio>
#include <algorithm>

static const int SW = 1280, SH = 720;
static const float PI = 3.1415926535f;
static const char* MAP[] = {
"################",
"#..............#",
"#..####........#",
"#..#..#........#",
"#..#..#....##..#",
"#..#..#....#...#",
"#..####....#...#",
"#..........#...#",
"#....##....#...#",
"#....#.....#...#",
"#....#.........#",
"#....######....#",
"#..............#",
"################"
};
static const int MW = 16, MH = 14;

struct Player { float x=2.5f, y=2.5f, angle=0.0f; } player;
static bool doorOpen = false;
static bool running = true;

static bool solid(int x, int y) {
    if (x < 0 || y < 0 || x >= MW || y >= MH) return true;
    if (doorOpen && x == 10 && y == 4) return false;
    return MAP[y][x] == '#';
}
static bool canMove(float x, float y) {
    const float r = 0.18f;
    return !solid((int)(x-r),(int)(y-r)) && !solid((int)(x+r),(int)(y-r)) &&
           !solid((int)(x-r),(int)(y+r)) && !solid((int)(x+r),(int)(y+r));
}
static void drawTextHint(SDL_Renderer* r) {
    SDL_SetRenderDrawColor(r, 225, 225, 210, 255);
    SDL_Rect panel{24, SH-86, 520, 58};
    SDL_SetRenderDrawColor(r, 5, 8, 12, 210); SDL_RenderFillRect(r, &panel);
    SDL_SetRenderDrawColor(r, 220, 190, 130, 255);
    SDL_RenderDrawRect(r, &panel);
    // Minimal controller/key legend using geometric marks; no font dependency.
    SDL_Rect key{42, SH-69, 28, 26}; SDL_RenderDrawRect(r, &key);
    SDL_RenderDrawLine(r, 48, SH-56, 64, SH-56);
    SDL_RenderDrawLine(r, 56, SH-64, 56, SH-48);
    SDL_Rect bar{88, SH-64, 430, 16}; SDL_RenderDrawRect(r, &bar);
    SDL_RenderDrawLine(r, 98, SH-56, 505, SH-56);
}
static void renderWorld(SDL_Renderer* renderer) {
    SDL_SetRenderDrawColor(renderer, 9, 13, 22, 255);
    SDL_Rect sky{0,0,SW,SH/2}; SDL_RenderFillRect(renderer,&sky);
    SDL_SetRenderDrawColor(renderer, 35, 31, 29, 255);
    SDL_Rect floor{0,SH/2,SW,SH/2}; SDL_RenderFillRect(renderer,&floor);

    const float fov = 1.08f;
    for (int x=0; x<SW; ++x) {
        float cameraX = 2.0f*x/(float)SW - 1.0f;
        float rayAngle = player.angle + std::atan(cameraX * std::tan(fov/2.0f));
        float rayX = std::cos(rayAngle), rayY = std::sin(rayAngle);
        int mapX=(int)player.x, mapY=(int)player.y;
        float deltaX = std::fabs(1.0f/(rayX==0?0.0001f:rayX));
        float deltaY = std::fabs(1.0f/(rayY==0?0.0001f:rayY));
        float sideX, sideY;
        int stepX, stepY, side=0;
        if(rayX<0){stepX=-1; sideX=(player.x-mapX)*deltaX;} else {stepX=1; sideX=(mapX+1.0f-player.x)*deltaX;}
        if(rayY<0){stepY=-1; sideY=(player.y-mapY)*deltaY;} else {stepY=1; sideY=(mapY+1.0f-player.y)*deltaY;}
        int guard=0;
        while(guard++<40 && !solid(mapX,mapY)){
            if(sideX<sideY){sideX+=deltaX; mapX+=stepX; side=0;}
            else {sideY+=deltaY; mapY+=stepY; side=1;}
        }
        float dist = side==0 ? (mapX-player.x+(1-stepX)/2.0f)/(rayX==0?0.0001f:rayX)
                             : (mapY-player.y+(1-stepY)/2.0f)/(rayY==0?0.0001f:rayY);
        dist = (dist < 0.0f) ? -dist : dist;
        if (dist < 0.08f) dist = 0.08f;
        int h=(int)(SH/(dist*1.15f)); int top=std::max(0,SH/2-h/2), bottom=std::min(SH,SH/2+h/2);
        int shade=(int)(175.0f/(1.0f+dist*0.18f));
        if(side) shade=(int)(shade*0.72f);
        bool stationWall = (mapX<8 && mapY<8);
        if(stationWall) SDL_SetRenderDrawColor(renderer, shade, shade*3/4, shade*2/3, 255);
        else SDL_SetRenderDrawColor(renderer, shade*2/3, shade*3/4, shade, 255);
        SDL_RenderDrawLine(renderer,x,top,x,bottom);
    }

    // Distant red warning light / visual focal point.
    SDL_SetRenderDrawColor(renderer, 120, 22, 18, 255);
    SDL_Rect light{SW/2-5, SH/2-95, 10, 10}; SDL_RenderFillRect(renderer,&light);
    // Crosshair
    SDL_SetRenderDrawColor(renderer, 225, 215, 190, 210);
    SDL_RenderDrawLine(renderer,SW/2-8,SH/2,SW/2+8,SH/2);
    SDL_RenderDrawLine(renderer,SW/2,SH/2-8,SW/2,SH/2+8);
    drawTextHint(renderer);
}
static void interact() {
    float tx=player.x+std::cos(player.angle)*1.2f;
    float ty=player.y+std::sin(player.angle)*1.2f;
    int gx=(int)tx, gy=(int)ty;
    if(gx==10 && gy==4) doorOpen=!doorOpen;
}
int main(int, char**) {
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER|SDL_INIT_JOYSTICK|SDL_INIT_AUDIO)!=0) return 1;
    SDL_Window* window=SDL_CreateWindow("AFTER HOURS - PS4 Prototype 0.1",
        SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,SW,SH,SDL_WINDOW_SHOWN);
    if(!window){SDL_Quit(); return 2;}
    SDL_Renderer* renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED);
    if(!renderer) renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    if(!renderer){SDL_DestroyWindow(window);SDL_Quit();return 3;}
    SDL_SetRelativeMouseMode(SDL_TRUE);
    SDL_GameController* pad=nullptr;
    for(int i=0;i<SDL_NumJoysticks();++i) if(SDL_IsGameController(i)){pad=SDL_GameControllerOpen(i); if(pad)break;}
    Uint32 last=SDL_GetTicks();
    while(running){
        Uint32 now=SDL_GetTicks(); float dt=std::min(0.05f,(now-last)/1000.0f); last=now;
        SDL_Event e;
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_QUIT) running=false;
            if(e.type==SDL_KEYDOWN){
                if(e.key.keysym.sym==SDLK_ESCAPE) running=false;
                if(e.key.keysym.sym==SDLK_e) interact();
            }
            if(e.type==SDL_MOUSEMOTION) player.angle += e.motion.xrel*0.0025f;
            if(e.type==SDL_CONTROLLERBUTTONDOWN){
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_A) interact();
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_START) running=false;
            }
        }
        const Uint8* keys=SDL_GetKeyboardState(nullptr);
        float forward=0, strafe=0, turn=0;
        if(keys[SDL_SCANCODE_W]||keys[SDL_SCANCODE_UP]) forward+=1;
        if(keys[SDL_SCANCODE_S]||keys[SDL_SCANCODE_DOWN]) forward-=1;
        if(keys[SDL_SCANCODE_A]) strafe-=1;
        if(keys[SDL_SCANCODE_D]) strafe+=1;
        if(keys[SDL_SCANCODE_LEFT]) turn-=1;
        if(keys[SDL_SCANCODE_RIGHT]) turn+=1;
        if(pad){
            float ly=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY)/32768.0f;
            float lx=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTX)/32768.0f;
            if(std::fabs(ly)>0.18f) forward=-ly;
            if(std::fabs(lx)>0.18f) turn=lx;
        }
        player.angle += turn*2.0f*dt;
        float speed=(keys[SDL_SCANCODE_LSHIFT]?3.0f:2.0f)*dt;
        float dx=(std::cos(player.angle)*forward-std::sin(player.angle)*strafe)*speed;
        float dy=(std::sin(player.angle)*forward+std::cos(player.angle)*strafe)*speed;
        if(canMove(player.x+dx,player.y)) player.x+=dx;
        if(canMove(player.x,player.y+dy)) player.y+=dy;
        renderWorld(renderer);
        SDL_RenderPresent(renderer);
        SDL_Delay(1);
    }
    if(pad) SDL_GameControllerClose(pad);
    SDL_DestroyRenderer(renderer); SDL_DestroyWindow(window); SDL_Quit();
    return 0;
}
