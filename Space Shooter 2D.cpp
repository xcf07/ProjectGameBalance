#include <windows.h>
#include <GL/gl.h>
#include <vector>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <cstring>

// ----------------- Data structs -----------------
struct Bullet { float x, y, speed; };
struct EnemyBullet { float x, y, sx, sy; };
struct EnemyShip {
    float x, y;
    float speed;
    int type;      // 0 = C1, 1 = C2, 2 = Heavy Shooter
    float size;
};
struct Meteor {
    float x, y, size, speed;
    float r, g, b;
};

// ----------------- Globals -----------------
std::vector<Bullet> playerBullets;
std::vector<EnemyBullet> enemyBullets;
std::vector<EnemyShip> enemyShips;
std::vector<Meteor> meteors;

float playerX = 0.0f, playerY = -0.8f;

bool keys[256];
bool running = true;

int score = 0;
int lives = 3;
bool gameOver = false;

DWORD lastShootTime = 0;
float shootCooldown = 220.0f;

int width = 800, height = 600;

DWORD lastEnemySpawnTick = 0;
DWORD lastMeteorSpawnTick = 0;
DWORD lastFrameTick = 0;

// BASE difficulty values
int enemyBaseSpawnRate = 45;
float enemyBaseSpeed = 0.0065f;

HDC g_hdc;
GLuint baseFont = 0;

enum GameState { MENU, GAME };
GameState currentState = MENU;

// ----------------- Timing for time-based difficulty -----------------
DWORD gameStartTick = 0; // set when game starts

// ----------------- Font -----------------
void BuildFont(HDC hDC) {
    baseFont = glGenLists(96);
    HFONT font = CreateFont(-18, 0, 0, 0, FW_BOLD,
        FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS,
        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
        FF_DONTCARE | DEFAULT_PITCH, "Consolas");
    SelectObject(hDC, font);
    wglUseFontBitmaps(hDC, 32, 96, baseFont);
}
void glPrint(const char *text, float x, float y) {
    glRasterPos2f(x, y);
    glListBase(baseFont - 32);
    glCallLists((GLsizei)strlen(text), GL_UNSIGNED_BYTE, (const GLubyte*)text);
}

// ----------------- Shapes -----------------
void DrawRect(float x, float y, float w, float h) {
    glBegin(GL_QUADS);
    glVertex2f(x - w/2, y - h/2);
    glVertex2f(x + w/2, y - h/2);
    glVertex2f(x + w/2, y + h/2);
    glVertex2f(x - w/2, y + h/2);
    glEnd();
}

void DrawMeteorShape(float x, float y, float size, float r, float g, float b) {
    glColor3f(r, g, b);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(x, y);
    for (int i = 0; i <= 12; ++i) {
        float ang = i * (2.0f * 3.14159265f / 12.0f);
        float rx = cos(ang) * size * (0.75f + (rand()/(float)RAND_MAX)*0.5f);
        float ry = sin(ang) * size * (0.75f + (rand()/(float)RAND_MAX)*0.5f);
        glVertex2f(x + rx, y + ry);
    }
    glEnd();
}

// ----------------- Player -----------------
void DrawPlayerShip(float x, float y, float s) {
    glBegin(GL_TRIANGLES);
    glColor3f(0.2f, 0.8f, 1.0f);
    glVertex2f(x, y + s*1.6f);
    glVertex2f(x - s*0.6f, y - s*1.0f);
    glVertex2f(x + s*0.6f, y - s*1.0f);
    glEnd();

    glColor3f(0.05f, 0.45f, 0.9f);
    DrawRect(x - s*0.9f, y - 0.4f*s, s*0.7f, s*1.0f);
    DrawRect(x + s*0.9f, y - 0.4f*s, s*0.7f, s*1.0f);

    float f = 0.08f * sin((float)GetTickCount() * 0.02f) + 0.18f;
    glBegin(GL_TRIANGLES);
    glColor3f(1.0f, 0.7f, 0.0f);
    glVertex2f(x, y - s*1.5f - f);
    glVertex2f(x - s*0.28f, y - s*1.5f);
    glVertex2f(x + s*0.28f, y - s*1.5f);
    glEnd();
}

// ----------------- Enemy Shapes -----------------
void DrawEnemy_C1(float x, float y, float s) {
    glColor3f(1.0f, 0.45f, 0.28f);
    glBegin(GL_TRIANGLES);
    glVertex2f(x, y + s*1.1f);
    glVertex2f(x - s*0.6f, y - s*0.9f);
    glVertex2f(x + s*0.6f, y - s*0.9f);
    glEnd();

    glColor3f(0.12f, 0.12f, 0.12f);
    DrawRect(x, y - s*0.05f, s*0.32f, s*0.46f);
}

void DrawEnemy_C2(float x, float y, float s) {
    glColor3f(1.0f, 0.85f, 0.3f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(x - s*0.15f, y);
    for (int i=0;i<=10;i++){
        float ang = -0.6f + i*(1.2f/10.0f);
        glVertex2f(x - s*0.15f + cos(ang)*s*1.0f, y + sin(ang)*s*0.9f);
    }
    glEnd();

    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(x + s*0.15f, y);
    for (int i=0;i<=10;i++){
        float ang = 3.14f-0.6f + i*(1.2f/10.0f);
        glVertex2f(x + s*0.15f + cos(ang)*s*1.0f, y + sin(ang)*s*0.9f);
    }
    glEnd();

    glColor3f(0.06f, 0.06f, 0.06f);
    DrawRect(x, y, s*0.28f, s*0.6f);
}

// ----------------- Spawning -----------------
void SpawnEnemy(float diffScale) {
    EnemyShip e;
    e.x = -0.85f + (rand()/(float)RAND_MAX) * 1.7f;
    e.y = 1.05f;

    float r = (rand()%1000)/1000.0f;
    if (r < 0.55f) e.type = 0;
    else if (r < 0.85f) e.type = 1;
    else e.type = 2;

    e.speed = enemyBaseSpeed * diffScale * (0.9f + (rand()%20)/100.0f);
    e.size = 0.06f + (rand()%12)/1000.0f;

    enemyShips.push_back(e);
}

void SpawnMeteor(float diffScale) {
    Meteor m;
    m.x = -1.0f + (rand()/(float)RAND_MAX) * 2.0f;
    m.y = 1.15f;
    m.size = 0.03f + (rand()/(float)RAND_MAX) * 0.06f;
    m.speed = (0.004f + (rand()/(float)RAND_MAX) * 0.006f) * diffScale;
    m.r = 0.6f + (rand()/(float)RAND_MAX) * 0.4f;
    m.g = 0.2f + (rand()/(float)RAND_MAX) * 0.4f;
    m.b = 0.0f;
    meteors.push_back(m);
}

// ----------------- Enemy Shooting -----------------
void EnemyShoot(EnemyShip &e, float diffScale) {
    if (e.type == 0) {
        if ((rand()%1000) < 10) {
            EnemyBullet b;
            b.x = e.x; b.y = e.y - e.size;
            b.sx = 0;
            b.sy = -0.012f * diffScale;
            enemyBullets.push_back(b);
        }
    }
    else if (e.type == 1) {
        if ((rand()%1000) < 18) {
            EnemyBullet b1, b2;
            b1.x = e.x - e.size*0.3f; b1.y = e.y;
            b1.sx = -0.004f;
            b1.sy = -0.0125f * diffScale;

            b2.x = e.x + e.size*0.3f; b2.y = e.y;
            b2.sx = 0.004f;
            b2.sy = -0.0125f * diffScale;

            enemyBullets.push_back(b1);
            enemyBullets.push_back(b2);
        }
    }
    else {
        if ((rand()%1000) < 22) {
            for (int i=-1;i<=1;i++){
                EnemyBullet b;
                b.x = e.x + i*0.02f;
                b.y = e.y - e.size;
                b.sx = i * 0.002f;
                b.sy = -0.013f * diffScale;
                enemyBullets.push_back(b);
            }
        }
    }
}

// ----------------- Update -----------------
void UpdateAll() {
    DWORD now = GetTickCount();

    // Difficulty scale based on TIME since game start (in seconds)
    float diff = 1.3f; // starting difficulty multiplier (makes game feel harder from start)
    if (gameStartTick != 0) {
        float elapsedSec = (now - gameStartTick) / 1000.0f;
        // increase difficulty over time: +1 every ~30 seconds, clamped
        diff = 1.5f + (elapsedSec / 30.0f);
        if (diff > 9.0f) diff = 9.0f;
    }

    int dynamicSpawnRate = (int)(enemyBaseSpawnRate / diff);
    if (dynamicSpawnRate < 12) dynamicSpawnRate = 12;

    // spawn enemies
    if (now - lastEnemySpawnTick > 250) {
        lastEnemySpawnTick = now;
        if ((rand() % dynamicSpawnRate) == 0)
            SpawnEnemy(diff);
    }

    // spawn meteors
    if (now - lastMeteorSpawnTick > 210) {
        lastMeteorSpawnTick = now;
        int meteorChance = (int)(40 / diff);
        if (meteorChance < 6) meteorChance = 6;
        if ((rand() % meteorChance) == 0)
            SpawnMeteor(diff);
    }

    // player bullets
    for (int i=0;i<(int)playerBullets.size();) {
        playerBullets[i].y += playerBullets[i].speed;
        if (playerBullets[i].y>1.2f) playerBullets.erase(playerBullets.begin()+i);
        else i++;
    }

    // enemy bullets
    for (int i=0;i<(int)enemyBullets.size();) {
        enemyBullets[i].x += enemyBullets[i].sx;
        enemyBullets[i].y += enemyBullets[i].sy;
        if (enemyBullets[i].y<-1.2f) enemyBullets.erase(enemyBullets.begin()+i);
        else i++;
    }

    // enemies
    for (int i=0;i<(int)enemyShips.size();) {
        EnemyShip &e = enemyShips[i];

        e.y -= e.speed;
        e.x += sin((now + i*25)*0.0013f) * 0.0019f;

        EnemyShoot(e, diff);

        if (e.y < -1.25f) {
            enemyShips.erase(enemyShips.begin()+i);
        } else i++;
    }

    // meteors
    for (int i=0;i<(int)meteors.size();) {
        meteors[i].y -= meteors[i].speed;
        meteors[i].x += sin((float)now*0.001f) * 0.0008f;
        if (meteors[i].y<-1.25f) meteors.erase(meteors.begin()+i);
        else i++;
    }

    // ---- bullet vs enemy ----
    for (int i=0;i<(int)playerBullets.size();) {
        bool removed = false;
        for (int j=0;j<(int)enemyShips.size();j++) {
            EnemyShip &e = enemyShips[j];
            if (fabs(playerBullets[i].x-e.x)<e.size &&
                fabs(playerBullets[i].y-e.y)<e.size) {
                enemyShips.erase(enemyShips.begin()+j);
                playerBullets.erase(playerBullets.begin()+i);
                removed = true;
                score += (e.type==1?20:(e.type==2?30:10));
                break;
            }
        }
        if (!removed) i++;
    }

    // ---- bullet vs meteor ----
    for (int i = 0; i < (int)playerBullets.size();) {
        bool removed = false;
        for (int j = 0; j < (int)meteors.size(); j++) {
            Meteor &m = meteors[j];
            if (fabs(playerBullets[i].x - m.x) < m.size &&
                fabs(playerBullets[i].y - m.y) < m.size) {
                meteors.erase(meteors.begin() + j);
                playerBullets.erase(playerBullets.begin() + i);
                removed = true;
                score += 5;
                break;
            }
        }
        if (!removed) i++;
    }

    // ---- enemy bullet vs player ----
    for (int i=0;i<(int)enemyBullets.size();) {
        if (fabs(enemyBullets[i].x-playerX)<0.06f &&
            fabs(enemyBullets[i].y-playerY)<0.08f) {
            enemyBullets.erase(enemyBullets.begin()+i);
            lives--;
            if (lives<=0) gameOver = true;
        } else i++;
    }

    // ---- enemy ship vs player ----
    for (int i = 0; i < (int)enemyShips.size();) {
        EnemyShip &e = enemyShips[i];
        if (fabs(e.x - playerX) < e.size &&
            fabs(e.y - playerY) < e.size) {

            enemyShips.erase(enemyShips.begin() + i);
            lives--;

            if (lives <= 0) gameOver = true;
        } else {
            i++;
        }
    }

    // ---- meteor vs player ----
    for (int i = 0; i < (int)meteors.size();) {
        if (fabs(meteors[i].x - playerX) < meteors[i].size &&
            fabs(meteors[i].y - playerY) < meteors[i].size) {
            meteors.erase(meteors.begin() + i);
            lives--;
            if (lives <= 0) gameOver = true;
        } else i++;
    }
}

// ----------------- Draw -----------------
void DrawAll() {
    glColor3f(0.02f,0.02f,0.05f);
    DrawRect(0,0,2,2);

    for (int i=0;i<(int)meteors.size();i++)
        DrawMeteorShape(meteors[i].x, meteors[i].y, meteors[i].size,
                         meteors[i].r, meteors[i].g, meteors[i].b);

    for (int i=0;i<(int)enemyShips.size();i++){
        EnemyShip &e = enemyShips[i];
        if (e.type==0) DrawEnemy_C1(e.x,e.y,e.size);
        else if (e.type==1) DrawEnemy_C2(e.x,e.y,e.size);
        else {
            glColor3f(0.3f,1.0f,0.4f);
            DrawEnemy_C1(e.x,e.y,e.size);
        }
    }

    glColor3f(1,0.2f,0.2f);
    for(int i=0;i<(int)enemyBullets.size();i++)
        DrawRect(enemyBullets[i].x,enemyBullets[i].y,0.012f,0.028f);

    DrawPlayerShip(playerX,playerY,0.055f);

    glColor3f(1,1,0.3f);
    for(int i=0;i<(int)playerBullets.size();i++)
        DrawRect(playerBullets[i].x,playerBullets[i].y,0.01f,0.03f);

    char buf[64];
    sprintf(buf,"Score: %d",score);
    glColor3f(0.6f,1,0.7f);
    glPrint(buf,-0.95f,0.92f);

    sprintf(buf,"Lives: %d",lives);
    glColor3f(1,0.6f,0.6f);
    glPrint(buf,0.7f,0.92f);

    if (gameOver){
        glColor3f(1,0.2f,0.2f);
        glPrint("GAME OVER",-0.15f,0.2f);
    }
}

// ----------------- Menu -----------------
void RenderMenu() {
    glColor3f(0.01f,0.02f,0.03f);
    DrawRect(0,0,2,2);
    glColor3f(0.3f,0.9f,1.0f);
    glPrint("SPACE SHOOTER 2D",-0.3f,0.4f);
    glColor3f(1,1,1);
    glPrint("Press ENTER to Start",-0.25f,0.1f);
    glPrint("ESC to Quit",-0.15f,-0.05f);
}

// ----------------- Input -----------------
LRESULT CALLBACK WndProcMain(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch(msg){
    case WM_CLOSE:
        running=false; PostQuitMessage(0); break;

    case WM_KEYDOWN:
        keys[wParam]=true;
        if(wParam==VK_ESCAPE){
            if(currentState==MENU) running=false;
            else currentState=MENU;
        }
        if(wParam==VK_RETURN){
            if(currentState==MENU){
                currentState=GAME;
                playerX=0; playerY=-0.8f;
                playerBullets.clear();
                enemyBullets.clear();
                enemyShips.clear();
                meteors.clear();
                score=0; lives=3; gameOver=false;
                gameStartTick = GetTickCount(); // start time for time-based difficulty
                lastEnemySpawnTick = gameStartTick;
                lastMeteorSpawnTick = gameStartTick;
                lastFrameTick = gameStartTick;
            }
            else if(currentState==GAME && gameOver){
                currentState=MENU;
            }
        }
        break;

    case WM_KEYUP:
        keys[wParam]=false; break;

    default:
        return DefWindowProc(hWnd,msg,wParam,lParam);
    }
    return 0;
}

// ----------------- WinMain -----------------
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    srand((unsigned)time(0));

    WNDCLASS wc; memset(&wc,0,sizeof(wc));
    wc.style=CS_OWNDC;
    wc.lpfnWndProc=WndProcMain;
    wc.hInstance=hInst;
    wc.lpszClassName="ShooterX";
    RegisterClass(&wc);

    HWND hwnd = CreateWindow("ShooterX","Space Shooter 2D",
        WS_OVERLAPPEDWINDOW|WS_VISIBLE,100,100,width,height,
        0,0,hInst,0);

    g_hdc=GetDC(hwnd);

    PIXELFORMATDESCRIPTOR pfd; memset(&pfd,0,sizeof(pfd));
    pfd.nSize=sizeof(pfd);
    pfd.nVersion=1;
    pfd.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;
    pfd.iPixelType=PFD_TYPE_RGBA;
    pfd.cColorBits=32;
    int pf=ChoosePixelFormat(g_hdc,&pfd);
    SetPixelFormat(g_hdc,pf,&pfd);

    HGLRC rc=wglCreateContext(g_hdc);
    wglMakeCurrent(g_hdc,rc);

    BuildFont(g_hdc);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-1,1,-1,1,-1,1);
    glMatrixMode(GL_MODELVIEW);

    MSG msg;
    while(running){
        while(PeekMessage(&msg,0,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT) running=false;
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }

        if(currentState==GAME && !gameOver){
            float m=0.03f;
            if(keys['A']||keys[VK_LEFT]) playerX-=m;
            if(keys['D']||keys[VK_RIGHT]) playerX+=m;
            if(keys['W']||keys[VK_UP]) playerY+=m;
            if(keys['S']||keys[VK_DOWN]) playerY-=m;

            if(playerX<-0.92f) playerX=-0.92f;
            if(playerX> 0.92f) playerX= 0.92f;
            if(playerY<-0.92f) playerY=-0.92f;
            if(playerY> 0.92f) playerY= 0.92f;

            DWORD now=GetTickCount();
            if(keys[VK_SPACE] && now-lastShootTime>shootCooldown){
                Bullet b;
                b.x=playerX; b.y=playerY+0.08f;
                b.speed=0.055f;
                playerBullets.push_back(b);
                lastShootTime=now;
            }
        }

        UpdateAll();
        if(currentState==MENU) RenderMenu();
        else DrawAll();

        SwapBuffers(g_hdc);
        Sleep(13);
    }

    return 0;
}

