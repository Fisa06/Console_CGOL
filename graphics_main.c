#define COBJMACROS
#define WIN32_LEAN_AND_MEAN

#include <ctype.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>
#include <windowsx.h>
#include <wchar.h>

#include "app_config.h"
#include "app_types.h"
#include "console_controls.h"
#include "simulation.h"
#include "world.h"

#define GFX_WORLD_WIDTH 960
#define GFX_WORLD_HEIGHT 540
#define GFX_FRAME_WIDTH 960
#define GFX_FRAME_HEIGHT 540
#define GFX_WINDOW_WIDTH 1280
#define GFX_WINDOW_HEIGHT 720
#define GFX_MIN_CELL_SIZE 1
#define GFX_MAX_CELL_SIZE 16
#define GFX_INITIAL_CELL_SIZE 4
#define GFX_MENU_COUNT 5

#define SAFE_RELEASE(object)                   \
    do {                                       \
        if ((object) != NULL) {                \
            (object)->lpVtbl->Release(object); \
            (object) = NULL;                   \
        }                                      \
    } while (0)

typedef struct {
    char text[96];
    DWORD expires_at;
} GfxActionMessage;

typedef struct {
    HWND window;
    IDXGISwapChain *swap_chain;
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    ID3D11RenderTargetView *render_target;
    ID3D11Texture2D *frame_texture;
    ID3D11ShaderResourceView *frame_texture_view;
    ID3D11SamplerState *frame_sampler;
    ID3D11VertexShader *vertex_shader;
    ID3D11PixelShader *pixel_shader;

    World world;
    World saved_world;
    Camera camera;
    EditCursor edit_cursor;
    Simulation simulation;
    AppState app_state;
    GfxActionMessage action_message;

    uint32_t *pixels;
    int running;
    int dirty;
    int frame_count;
    DWORD last_title_at;
    char adapter_name[128];

    int cell_size;
    int show_hud;
    int show_minimap;
    int main_menu_selected;
    int pregen_menu_selected;
    int pregen_scroll_offset;
} GraphicsApp;

static const char *MAIN_MENU_OPTIONS[GFX_MENU_COUNT] = {
    "START GAME",
    "RANDOM MAP",
    "MAPS",
    "HELP",
    "EXIT"
};

static uint32_t rgba(unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static void show_error(const char *title, const char *message) {
    MessageBoxA(NULL, message, title, MB_OK | MB_ICONERROR);
}

static short gfx_visible_width(const GraphicsApp *app) {
    return (short)(GFX_FRAME_WIDTH / app->cell_size);
}

static short gfx_visible_height(const GraphicsApp *app) {
    return (short)(GFX_FRAME_HEIGHT / app->cell_size);
}

static void mark_dirty(GraphicsApp *app) {
    app->dirty = 1;
}

static void show_action(GraphicsApp *app, const char *text) {
    snprintf(app->action_message.text, sizeof(app->action_message.text), "%s", text);
    app->action_message.expires_at = GetTickCount() + ACTION_MESSAGE_DURATION_MS;
    mark_dirty(app);
}

static const char *visible_action_text(GraphicsApp *app) {
    if (app->action_message.text[0] == '\0') {
        return NULL;
    }

    if ((LONG)(GetTickCount() - app->action_message.expires_at) >= 0) {
        app->action_message.text[0] = '\0';
        app->action_message.expires_at = 0;
        mark_dirty(app);
        return NULL;
    }

    return app->action_message.text;
}

static int action_message_active(const GraphicsApp *app) {
    return app->action_message.text[0] != '\0' &&
           (LONG)(GetTickCount() - app->action_message.expires_at) < 0;
}

static void release_render_target(GraphicsApp *app) {
    if (app->context != NULL) {
        ID3D11RenderTargetView *empty_target = NULL;
        ID3D11DeviceContext_OMSetRenderTargets(app->context, 1, &empty_target, NULL);
    }

    SAFE_RELEASE(app->render_target);
}

static void cleanup_graphics_app(GraphicsApp *app) {
    release_render_target(app);
    SAFE_RELEASE(app->pixel_shader);
    SAFE_RELEASE(app->vertex_shader);
    SAFE_RELEASE(app->frame_sampler);
    SAFE_RELEASE(app->frame_texture_view);
    SAFE_RELEASE(app->frame_texture);
    SAFE_RELEASE(app->context);
    SAFE_RELEASE(app->device);
    SAFE_RELEASE(app->swap_chain);
    free(app->pixels);
    app->pixels = NULL;
    free(app->world.cells);
    app->world.cells = NULL;
    free(app->saved_world.cells);
    app->saved_world.cells = NULL;
}

static void copy_adapter_name(char *destination, size_t destination_size, const WCHAR *source) {
    if (destination == NULL || destination_size == 0) {
        return;
    }

    destination[0] = '\0';
    WideCharToMultiByte(CP_UTF8, 0, source, -1, destination, (int)destination_size, NULL, NULL);
    destination[destination_size - 1] = '\0';
}

static IDXGIAdapter1 *find_nvidia_adapter(char *adapter_name, size_t adapter_name_size) {
    IDXGIFactory1 *factory = NULL;
    IDXGIAdapter1 *adapter = NULL;
    HRESULT result = CreateDXGIFactory1(&IID_IDXGIFactory1, (void **)&factory);

    if (FAILED(result)) {
        return NULL;
    }

    for (UINT index = 0; IDXGIFactory1_EnumAdapters1(factory, index, &adapter) != DXGI_ERROR_NOT_FOUND; ++index) {
        DXGI_ADAPTER_DESC1 description;

        if (SUCCEEDED(IDXGIAdapter1_GetDesc1(adapter, &description)) &&
            (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 &&
            wcsstr(description.Description, L"NVIDIA") != NULL) {
            copy_adapter_name(adapter_name, adapter_name_size, description.Description);
            SAFE_RELEASE(factory);
            return adapter;
        }

        SAFE_RELEASE(adapter);
    }

    SAFE_RELEASE(factory);
    return NULL;
}

static int create_render_target(GraphicsApp *app) {
    ID3D11Texture2D *back_buffer = NULL;
    HRESULT result = IDXGISwapChain_GetBuffer(app->swap_chain, 0, &IID_ID3D11Texture2D, (void **)&back_buffer);

    if (FAILED(result)) {
        return 0;
    }

    result = ID3D11Device_CreateRenderTargetView(app->device, (ID3D11Resource *)back_buffer, NULL, &app->render_target);
    SAFE_RELEASE(back_buffer);
    return SUCCEEDED(result);
}

static int resize_swap_chain(GraphicsApp *app, int width, int height) {
    HRESULT result;

    if (width <= 0 || height <= 0 || app->swap_chain == NULL) {
        return 1;
    }

    release_render_target(app);
    result = IDXGISwapChain_ResizeBuffers(app->swap_chain, 0, (UINT)width, (UINT)height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(result)) {
        return 0;
    }

    mark_dirty(app);
    return create_render_target(app);
}

static int compile_shader(const char *source, const char *entry, const char *target, ID3DBlob **shader_blob) {
    ID3DBlob *errors = NULL;
    HRESULT result = D3DCompile(
        source,
        strlen(source),
        NULL,
        NULL,
        NULL,
        entry,
        target,
        D3DCOMPILE_ENABLE_STRICTNESS,
        0,
        shader_blob,
        &errors);

    if (FAILED(result)) {
        if (errors != NULL) {
            show_error("Shader compile failed", (const char *)ID3D10Blob_GetBufferPointer(errors));
            ID3D10Blob_Release(errors);
        } else {
            show_error("Shader compile failed", "Direct3D could not compile a shader.");
        }
        return 0;
    }

    SAFE_RELEASE(errors);
    return 1;
}

static int create_shaders(GraphicsApp *app) {
    static const char *shader_source =
        "Texture2D frame_texture : register(t0);\n"
        "SamplerState frame_sampler : register(s0);\n"
        "struct VSOut { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };\n"
        "VSOut vs_main(uint vertex_id : SV_VertexID) {\n"
        "    float2 positions[3] = { float2(-1.0, -1.0), float2(-1.0, 3.0), float2(3.0, -1.0) };\n"
        "    float2 uvs[3] = { float2(0.0, 1.0), float2(0.0, -1.0), float2(2.0, 1.0) };\n"
        "    VSOut output;\n"
        "    output.position = float4(positions[vertex_id], 0.0, 1.0);\n"
        "    output.uv = uvs[vertex_id];\n"
        "    return output;\n"
        "}\n"
        "float4 ps_main(VSOut input) : SV_Target {\n"
        "    return frame_texture.Sample(frame_sampler, input.uv);\n"
        "}\n";
    ID3DBlob *vertex_blob = NULL;
    ID3DBlob *pixel_blob = NULL;
    HRESULT result;

    if (!compile_shader(shader_source, "vs_main", "vs_4_0", &vertex_blob)) {
        return 0;
    }
    if (!compile_shader(shader_source, "ps_main", "ps_4_0", &pixel_blob)) {
        SAFE_RELEASE(vertex_blob);
        return 0;
    }

    result = ID3D11Device_CreateVertexShader(
        app->device,
        ID3D10Blob_GetBufferPointer(vertex_blob),
        ID3D10Blob_GetBufferSize(vertex_blob),
        NULL,
        &app->vertex_shader);
    if (FAILED(result)) {
        SAFE_RELEASE(vertex_blob);
        SAFE_RELEASE(pixel_blob);
        return 0;
    }

    result = ID3D11Device_CreatePixelShader(
        app->device,
        ID3D10Blob_GetBufferPointer(pixel_blob),
        ID3D10Blob_GetBufferSize(pixel_blob),
        NULL,
        &app->pixel_shader);

    SAFE_RELEASE(vertex_blob);
    SAFE_RELEASE(pixel_blob);
    return SUCCEEDED(result);
}

static int create_frame_texture(GraphicsApp *app) {
    D3D11_TEXTURE2D_DESC texture_description;
    D3D11_SHADER_RESOURCE_VIEW_DESC view_description;
    D3D11_SAMPLER_DESC sampler_description;
    HRESULT result;

    memset(&texture_description, 0, sizeof(texture_description));
    texture_description.Width = GFX_FRAME_WIDTH;
    texture_description.Height = GFX_FRAME_HEIGHT;
    texture_description.MipLevels = 1;
    texture_description.ArraySize = 1;
    texture_description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture_description.SampleDesc.Count = 1;
    texture_description.Usage = D3D11_USAGE_DEFAULT;
    texture_description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    result = ID3D11Device_CreateTexture2D(app->device, &texture_description, NULL, &app->frame_texture);
    if (FAILED(result)) {
        return 0;
    }

    memset(&view_description, 0, sizeof(view_description));
    view_description.Format = texture_description.Format;
    view_description.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view_description.Texture2D.MipLevels = 1;
    result = ID3D11Device_CreateShaderResourceView(
        app->device,
        (ID3D11Resource *)app->frame_texture,
        &view_description,
        &app->frame_texture_view);
    if (FAILED(result)) {
        return 0;
    }

    memset(&sampler_description, 0, sizeof(sampler_description));
    sampler_description.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sampler_description.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_description.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_description.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_description.MaxLOD = D3D11_FLOAT32_MAX;
    result = ID3D11Device_CreateSamplerState(app->device, &sampler_description, &app->frame_sampler);
    return SUCCEEDED(result);
}

static int initialize_d3d(GraphicsApp *app) {
    DXGI_SWAP_CHAIN_DESC swap_description;
    D3D_FEATURE_LEVEL feature_levels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0
    };
    D3D_FEATURE_LEVEL feature_level;
    IDXGIAdapter1 *preferred_adapter;
    HRESULT result;

    memset(&swap_description, 0, sizeof(swap_description));
    swap_description.BufferDesc.Width = GFX_WINDOW_WIDTH;
    swap_description.BufferDesc.Height = GFX_WINDOW_HEIGHT;
    swap_description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swap_description.SampleDesc.Count = 1;
    swap_description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swap_description.BufferCount = 2;
    swap_description.OutputWindow = app->window;
    swap_description.Windowed = TRUE;
    swap_description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    preferred_adapter = find_nvidia_adapter(app->adapter_name, sizeof(app->adapter_name));
    result = D3D11CreateDeviceAndSwapChain(
        (IDXGIAdapter *)preferred_adapter,
        preferred_adapter != NULL ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
        NULL,
        0,
        feature_levels,
        (UINT)(sizeof(feature_levels) / sizeof(feature_levels[0])),
        D3D11_SDK_VERSION,
        &swap_description,
        &app->swap_chain,
        &app->device,
        &feature_level,
        &app->context);
    SAFE_RELEASE(preferred_adapter);

    if (FAILED(result)) {
        snprintf(app->adapter_name, sizeof(app->adapter_name), "Direct3D hardware");
        result = D3D11CreateDeviceAndSwapChain(
            NULL,
            D3D_DRIVER_TYPE_HARDWARE,
            NULL,
            0,
            feature_levels,
            (UINT)(sizeof(feature_levels) / sizeof(feature_levels[0])),
            D3D11_SDK_VERSION,
            &swap_description,
            &app->swap_chain,
            &app->device,
            &feature_level,
            &app->context);
    }

    if (FAILED(result)) {
        snprintf(app->adapter_name, sizeof(app->adapter_name), "Direct3D WARP");
        result = D3D11CreateDeviceAndSwapChain(
            NULL,
            D3D_DRIVER_TYPE_WARP,
            NULL,
            0,
            feature_levels,
            (UINT)(sizeof(feature_levels) / sizeof(feature_levels[0])),
            D3D11_SDK_VERSION,
            &swap_description,
            &app->swap_chain,
            &app->device,
            &feature_level,
            &app->context);
    }

    if (FAILED(result)) {
        return 0;
    }
    if (app->adapter_name[0] == '\0') {
        snprintf(app->adapter_name, sizeof(app->adapter_name), "Direct3D hardware");
    }

    return create_render_target(app) && create_shaders(app) && create_frame_texture(app);
}

static void initialize_simulation_state(Simulation *simulation) {
    DWORD now = GetTickCount();

    simulation->last_step_at = now;
    simulation->last_speed_change_at = now;
    simulation->step_delay_ms = INITIAL_SIMULATION_DELAY_MS;
    simulation->last_reset_at = now;
    simulation->last_downscale_at = now;
    simulation->last_pause_toggle_at = now;
    simulation->last_clear_at = now;
    simulation->paused = 1;
}

static int initialize_life(GraphicsApp *app) {
    size_t pixel_count = (size_t)GFX_FRAME_WIDTH * (size_t)GFX_FRAME_HEIGHT;

    if (!create_world(&app->world, GFX_WORLD_WIDTH, GFX_WORLD_HEIGHT)) {
        return 0;
    }
    if (!create_world(&app->saved_world, GFX_WORLD_WIDTH, GFX_WORLD_HEIGHT)) {
        return 0;
    }

    seed_demo_patterns(&app->world);
    copy_world_interior(&app->saved_world, &app->world);
    initialize_simulation_state(&app->simulation);
    reset_edit_cursor(&app->edit_cursor, &app->world);
    center_camera(&app->camera, &app->world, gfx_visible_width(app), gfx_visible_height(app));

    app->pixels = (uint32_t *)malloc(pixel_count * sizeof(uint32_t));
    if (app->pixels == NULL) {
        return 0;
    }

    app->running = 1;
    app->dirty = 1;
    app->last_title_at = GetTickCount();
    app->app_state = APP_STATE_MENU;
    app->cell_size = GFX_INITIAL_CELL_SIZE;
    app->show_hud = 1;
    app->show_minimap = 0;
    return 1;
}

static const char **glyph_for_char(char character) {
    static const char *unknown[] = {"11110", "00001", "00110", "00100", "00000", "00100", "00000"};
    static const char *space[] = {"00000", "00000", "00000", "00000", "00000", "00000", "00000"};
    static const char *colon[] = {"00000", "00100", "00100", "00000", "00100", "00100", "00000"};
    static const char *slash[] = {"00001", "00010", "00010", "00100", "01000", "01000", "10000"};
    static const char *dash[] = {"00000", "00000", "00000", "11111", "00000", "00000", "00000"};
    static const char *plus[] = {"00000", "00100", "00100", "11111", "00100", "00100", "00000"};
    static const char *dot[] = {"00000", "00000", "00000", "00000", "00000", "01100", "01100"};
    static const char *lt[] = {"00010", "00100", "01000", "10000", "01000", "00100", "00010"};
    static const char *gt[] = {"01000", "00100", "00010", "00001", "00010", "00100", "01000"};
    static const char *zero[] = {"01110", "10001", "10011", "10101", "11001", "10001", "01110"};
    static const char *one[] = {"00100", "01100", "00100", "00100", "00100", "00100", "01110"};
    static const char *two[] = {"01110", "10001", "00001", "00010", "00100", "01000", "11111"};
    static const char *three[] = {"11110", "00001", "00001", "01110", "00001", "00001", "11110"};
    static const char *four[] = {"00010", "00110", "01010", "10010", "11111", "00010", "00010"};
    static const char *five[] = {"11111", "10000", "10000", "11110", "00001", "00001", "11110"};
    static const char *six[] = {"01110", "10000", "10000", "11110", "10001", "10001", "01110"};
    static const char *seven[] = {"11111", "00001", "00010", "00100", "01000", "01000", "01000"};
    static const char *eight[] = {"01110", "10001", "10001", "01110", "10001", "10001", "01110"};
    static const char *nine[] = {"01110", "10001", "10001", "01111", "00001", "00001", "01110"};
    static const char *a[] = {"01110", "10001", "10001", "11111", "10001", "10001", "10001"};
    static const char *b[] = {"11110", "10001", "10001", "11110", "10001", "10001", "11110"};
    static const char *c[] = {"01110", "10001", "10000", "10000", "10000", "10001", "01110"};
    static const char *d[] = {"11110", "10001", "10001", "10001", "10001", "10001", "11110"};
    static const char *e[] = {"11111", "10000", "10000", "11110", "10000", "10000", "11111"};
    static const char *f[] = {"11111", "10000", "10000", "11110", "10000", "10000", "10000"};
    static const char *g[] = {"01110", "10001", "10000", "10111", "10001", "10001", "01110"};
    static const char *h[] = {"10001", "10001", "10001", "11111", "10001", "10001", "10001"};
    static const char *i[] = {"01110", "00100", "00100", "00100", "00100", "00100", "01110"};
    static const char *j[] = {"00111", "00010", "00010", "00010", "10010", "10010", "01100"};
    static const char *k[] = {"10001", "10010", "10100", "11000", "10100", "10010", "10001"};
    static const char *l[] = {"10000", "10000", "10000", "10000", "10000", "10000", "11111"};
    static const char *m[] = {"10001", "11011", "10101", "10101", "10001", "10001", "10001"};
    static const char *n[] = {"10001", "11001", "10101", "10011", "10001", "10001", "10001"};
    static const char *o[] = {"01110", "10001", "10001", "10001", "10001", "10001", "01110"};
    static const char *p[] = {"11110", "10001", "10001", "11110", "10000", "10000", "10000"};
    static const char *q[] = {"01110", "10001", "10001", "10001", "10101", "10010", "01101"};
    static const char *r[] = {"11110", "10001", "10001", "11110", "10100", "10010", "10001"};
    static const char *s[] = {"01111", "10000", "10000", "01110", "00001", "00001", "11110"};
    static const char *t[] = {"11111", "00100", "00100", "00100", "00100", "00100", "00100"};
    static const char *u[] = {"10001", "10001", "10001", "10001", "10001", "10001", "01110"};
    static const char *v[] = {"10001", "10001", "10001", "10001", "10001", "01010", "00100"};
    static const char *w[] = {"10001", "10001", "10001", "10101", "10101", "10101", "01010"};
    static const char *x[] = {"10001", "10001", "01010", "00100", "01010", "10001", "10001"};
    static const char *y[] = {"10001", "10001", "01010", "00100", "00100", "00100", "00100"};
    static const char *z[] = {"11111", "00001", "00010", "00100", "01000", "10000", "11111"};

    character = (char)toupper((unsigned char)character);
    switch (character) {
        case ' ': return space;
        case ':': return colon;
        case '/': return slash;
        case '-': return dash;
        case '+': return plus;
        case '.': return dot;
        case '<': return lt;
        case '>': return gt;
        case '0': return zero;
        case '1': return one;
        case '2': return two;
        case '3': return three;
        case '4': return four;
        case '5': return five;
        case '6': return six;
        case '7': return seven;
        case '8': return eight;
        case '9': return nine;
        case 'A': return a;
        case 'B': return b;
        case 'C': return c;
        case 'D': return d;
        case 'E': return e;
        case 'F': return f;
        case 'G': return g;
        case 'H': return h;
        case 'I': return i;
        case 'J': return j;
        case 'K': return k;
        case 'L': return l;
        case 'M': return m;
        case 'N': return n;
        case 'O': return o;
        case 'P': return p;
        case 'Q': return q;
        case 'R': return r;
        case 'S': return s;
        case 'T': return t;
        case 'U': return u;
        case 'V': return v;
        case 'W': return w;
        case 'X': return x;
        case 'Y': return y;
        case 'Z': return z;
        default: return unknown;
    }
}

static void fill_rect(GraphicsApp *app, int x, int y, int width, int height, uint32_t color) {
    int start_x = x < 0 ? 0 : x;
    int start_y = y < 0 ? 0 : y;
    int end_x = x + width > GFX_FRAME_WIDTH ? GFX_FRAME_WIDTH : x + width;
    int end_y = y + height > GFX_FRAME_HEIGHT ? GFX_FRAME_HEIGHT : y + height;

    if (end_x <= start_x || end_y <= start_y) {
        return;
    }

    for (int row = start_y; row < end_y; ++row) {
        for (int col = start_x; col < end_x; ++col) {
            app->pixels[row * GFX_FRAME_WIDTH + col] = color;
        }
    }
}

static void draw_box(GraphicsApp *app, int x, int y, int width, int height, uint32_t color) {
    fill_rect(app, x, y, width, 2, color);
    fill_rect(app, x, y + height - 2, width, 2, color);
    fill_rect(app, x, y, 2, height, color);
    fill_rect(app, x + width - 2, y, 2, height, color);
}

static void draw_text(GraphicsApp *app, int x, int y, const char *text, int scale, uint32_t color) {
    int cursor_x = x;

    if (text == NULL) {
        return;
    }

    for (int index = 0; text[index] != '\0'; ++index) {
        const char **glyph = glyph_for_char(text[index]);

        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (glyph[row][col] == '1') {
                    fill_rect(app, cursor_x + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }

        cursor_x += 6 * scale;
    }
}

static int text_width(const char *text, int scale) {
    return text == NULL ? 0 : (int)strlen(text) * 6 * scale;
}

static void draw_centered_text(GraphicsApp *app, int y, const char *text, int scale, uint32_t color) {
    draw_text(app, (GFX_FRAME_WIDTH - text_width(text, scale)) / 2, y, text, scale, color);
}

static uint32_t cell_color(char cell) {
    if (cell == LIVE_CELL) {
        return rgba(112, 244, 210, 255);
    }
    if (cell == BORDER_CELL) {
        return rgba(84, 98, 116, 255);
    }
    return rgba(6, 8, 11, 255);
}

static void clear_frame(GraphicsApp *app, uint32_t color) {
    for (int index = 0; index < GFX_FRAME_WIDTH * GFX_FRAME_HEIGHT; ++index) {
        app->pixels[index] = color;
    }
}

static void draw_world_view(GraphicsApp *app) {
    int cell_size = app->cell_size;
    int visible_w = gfx_visible_width(app);
    int visible_h = gfx_visible_height(app);

    clear_frame(app, rgba(5, 7, 10, 255));

    if (cell_size == 1) {
        for (int y = 0; y < GFX_FRAME_HEIGHT; ++y) {
            int world_y = app->camera.y + y;
            if (world_y >= app->world.height) {
                world_y = app->world.height - 1;
            }

            for (int x = 0; x < GFX_FRAME_WIDTH; ++x) {
                int world_x = app->camera.x + x;
                if (world_x >= app->world.width) {
                    world_x = app->world.width - 1;
                }
                app->pixels[y * GFX_FRAME_WIDTH + x] = cell_color(app->world.cells[world_y * app->world.width + world_x]);
            }
        }
        return;
    }

    for (int y = 0; y <= visible_h; ++y) {
        int world_y = app->camera.y + y;
        if (world_y >= app->world.height) {
            world_y = app->world.height - 1;
        }

        for (int x = 0; x <= visible_w; ++x) {
            int world_x = app->camera.x + x;
            if (world_x >= app->world.width) {
                world_x = app->world.width - 1;
            }

            fill_rect(
                app,
                x * cell_size,
                y * cell_size,
                cell_size,
                cell_size,
                cell_color(app->world.cells[world_y * app->world.width + world_x]));
        }
    }
}

static void draw_minimap(GraphicsApp *app) {
    int width = 180;
    int height = 92;
    int x = GFX_FRAME_WIDTH - width - 16;
    int y = GFX_FRAME_HEIGHT - height - 16;
    uint32_t border = rgba(210, 230, 245, 255);
    uint32_t live = rgba(112, 244, 210, 255);
    uint32_t dead = rgba(15, 20, 26, 255);
    int map_x = x + 8;
    int map_y = y + 22;
    int map_w = width - 16;
    int map_h = height - 30;

    fill_rect(app, x, y, width, height, rgba(8, 13, 20, 240));
    draw_box(app, x, y, width, height, border);
    draw_text(app, x + 10, y + 7, "MINIMAP", 2, border);

    for (int py = 0; py < map_h; ++py) {
        int world_y = (py * app->world.height) / map_h;
        for (int px = 0; px < map_w; ++px) {
            int world_x = (px * app->world.width) / map_w;
            uint32_t color = app->world.cells[world_y * app->world.width + world_x] == LIVE_CELL ? live : dead;
            app->pixels[(map_y + py) * GFX_FRAME_WIDTH + (map_x + px)] = color;
        }
    }

    {
        int view_x = map_x + (app->camera.x * map_w) / app->world.width;
        int view_y = map_y + (app->camera.y * map_h) / app->world.height;
        int view_w = (gfx_visible_width(app) * map_w) / app->world.width;
        int view_h = (gfx_visible_height(app) * map_h) / app->world.height;

        if (view_w < 2) view_w = 2;
        if (view_h < 2) view_h = 2;
        draw_box(app, view_x, view_y, view_w, view_h, rgba(255, 236, 140, 255));
    }
}

static void draw_hud(GraphicsApp *app, const char *mode_title) {
    char line[96];
    uint32_t text = rgba(222, 238, 246, 255);
    int x = 14;
    int y = 14;

    fill_rect(app, x, y, 288, 154, rgba(8, 13, 20, 235));
    draw_box(app, x, y, 288, 154, rgba(138, 198, 224, 255));
    draw_text(app, x + 12, y + 12, mode_title, 2, rgba(112, 244, 210, 255));
    snprintf(line, sizeof(line), "SPEED: %luMS", (unsigned long)app->simulation.step_delay_ms);
    draw_text(app, x + 12, y + 36, line, 2, text);
    snprintf(line, sizeof(line), "ZOOM: %DX", app->cell_size);
    draw_text(app, x + 12, y + 58, line, 2, text);
    draw_text(app, x + 12, y + 82, "ARROWS MOVE CAMERA", 1, text);
    draw_text(app, x + 12, y + 96, "CTRL+ARROWS FAST", 1, text);
    draw_text(app, x + 12, y + 110, "+/- ZOOM  H HUD", 1, text);
    draw_text(app, x + 12, y + 124, "M MINIMAP  ESC BACK", 1, text);
    draw_text(app, x + 12, y + 138, app->simulation.paused ? "PAUSED" : "RUNNING", 1, rgba(255, 236, 140, 255));
}

static void draw_action_overlay(GraphicsApp *app) {
    const char *message = visible_action_text(app);
    int width;
    int x;
    int y = GFX_FRAME_HEIGHT - 58;

    if (message == NULL) {
        return;
    }

    width = text_width(message, 2) + 32;
    x = (GFX_FRAME_WIDTH - width) / 2;
    fill_rect(app, x, y, width, 38, rgba(8, 13, 20, 245));
    draw_box(app, x, y, width, 38, rgba(255, 236, 140, 255));
    draw_text(app, x + 16, y + 12, message, 2, rgba(255, 236, 140, 255));
}

static void draw_selected_pattern(GraphicsApp *app) {
    int cell_size = app->cell_size;
    const PatternDef *pattern = get_edit_pattern(app->edit_cursor.selected_pattern);
    uint32_t cursor_color = rgba(255, 83, 99, 255);

    if (!app->edit_cursor.visible) {
        return;
    }

    if (pattern->height <= 0) {
        fill_rect(
            app,
            (app->edit_cursor.x - app->camera.x) * cell_size,
            (app->edit_cursor.y - app->camera.y) * cell_size,
            cell_size,
            cell_size,
            cursor_color);
        return;
    }

    for (int py = 0; py < pattern->height; ++py) {
        int pattern_width = (int)strlen(pattern->rows[py]);
        for (int px = 0; px < pattern_width; ++px) {
            if (pattern->rows[py][px] == '#') {
                fill_rect(
                    app,
                    (app->edit_cursor.x + px - app->camera.x) * cell_size,
                    (app->edit_cursor.y + py - app->camera.y) * cell_size,
                    cell_size,
                    cell_size,
                    cursor_color);
            }
        }
    }
}

static void build_menu_frame(GraphicsApp *app) {
    clear_frame(app, rgba(5, 8, 12, 255));
    draw_centered_text(app, 96, "GAME OF LIFE", 5, rgba(112, 244, 210, 255));
    draw_centered_text(app, 154, "DIRECT3D GRAPHICS MODE", 2, rgba(222, 238, 246, 255));

    for (int index = 0; index < GFX_MENU_COUNT; ++index) {
        int y = 230 + index * 42;
        uint32_t color = index == app->main_menu_selected ? rgba(255, 236, 140, 255) : rgba(222, 238, 246, 255);
        char line[64];

        snprintf(line, sizeof(line), "%s %s %s", index == app->main_menu_selected ? ">" : " ", MAIN_MENU_OPTIONS[index], index == app->main_menu_selected ? "<" : " ");
        draw_centered_text(app, y, line, 3, color);
    }

    draw_centered_text(app, 486, "W/S OR ARROWS  ENTER SELECT", 2, rgba(138, 198, 224, 255));
}

static void build_pregen_frame(GraphicsApp *app) {
    int count = get_pregen_map_option_count();
    int option_count = count + 1;
    int visible_count = option_count < 10 ? option_count : 10;

    clear_frame(app, rgba(5, 8, 12, 255));
    draw_centered_text(app, 52, "MAPS", 5, rgba(112, 244, 210, 255));

    if (app->pregen_menu_selected < app->pregen_scroll_offset) {
        app->pregen_scroll_offset = app->pregen_menu_selected;
    }
    if (app->pregen_menu_selected >= app->pregen_scroll_offset + visible_count) {
        app->pregen_scroll_offset = app->pregen_menu_selected - visible_count + 1;
    }
    if (app->pregen_scroll_offset < 0) {
        app->pregen_scroll_offset = 0;
    }
    if (app->pregen_scroll_offset > option_count - visible_count) {
        app->pregen_scroll_offset = option_count - visible_count;
    }

    for (int index = 0; index < visible_count; ++index) {
        int option_index = app->pregen_scroll_offset + index;
        int y = 142 + index * 34;
        uint32_t color = option_index == app->pregen_menu_selected ? rgba(255, 236, 140, 255) : rgba(222, 238, 246, 255);
        char line[96];

        if (option_index < count) {
            snprintf(line, sizeof(line), "%s %s", option_index == app->pregen_menu_selected ? ">" : " ", get_pregen_map_option_name(option_index));
        } else {
            snprintf(line, sizeof(line), "%s BACK", option_index == app->pregen_menu_selected ? ">" : " ");
        }

        draw_centered_text(app, y, line, 2, color);
    }
}

static void build_help_frame(GraphicsApp *app) {
    static const char *lines[] = {
        "EDIT MODE",
        "WASD MOVE CURSOR",
        "SPACE PLACE SELECTED TOOL",
        "0-9 SELECT TOOL",
        "LEFT MOUSE PAINTS LIVE",
        "RIGHT MOUSE ERASES",
        "ENTER START SIMULATION",
        "",
        "RUN MODE",
        "P OR SPACE PAUSE",
        "Q/E SPEED",
        "R RESET  N RANDOM",
        "C CLEAR  +/- ZOOM",
        "ESC BACK"
    };
    int line_count = (int)(sizeof(lines) / sizeof(lines[0]));

    clear_frame(app, rgba(5, 8, 12, 255));
    draw_centered_text(app, 34, "HELP", 5, rgba(112, 244, 210, 255));

    for (int index = 0; index < line_count; ++index) {
        draw_centered_text(app, 112 + index * 28, lines[index], 2, rgba(222, 238, 246, 255));
    }
}

static void build_edit_frame(GraphicsApp *app) {
    char line[96];

    draw_world_view(app);
    draw_selected_pattern(app);

    if (app->show_hud) {
        draw_hud(app, "EDIT MODE");
        snprintf(line, sizeof(line), "TOOL: %s", get_edit_pattern(app->edit_cursor.selected_pattern)->name);
        draw_text(app, 26, 184, line, 1, rgba(255, 236, 140, 255));
        draw_text(app, 26, 198, "WASD CURSOR  SPACE PLACE", 1, rgba(222, 238, 246, 255));
        draw_text(app, 26, 212, "ENTER START  C CLEAR", 1, rgba(222, 238, 246, 255));
    }

    if (app->show_minimap) {
        draw_minimap(app);
    }
    draw_action_overlay(app);
}

static void build_running_frame(GraphicsApp *app) {
    draw_world_view(app);

    if (app->show_hud) {
        draw_hud(app, "RUN MODE");
        draw_text(app, 26, 184, "P PAUSE  Q/E SPEED", 1, rgba(222, 238, 246, 255));
        draw_text(app, 26, 198, "R RESET  N RANDOM", 1, rgba(222, 238, 246, 255));
    }

    if (app->show_minimap) {
        draw_minimap(app);
    }
    draw_action_overlay(app);
}

static void build_frame(GraphicsApp *app) {
    switch (app->app_state) {
        case APP_STATE_MENU:
            build_menu_frame(app);
            break;
        case APP_STATE_PREGEN_MENU:
            build_pregen_frame(app);
            break;
        case APP_STATE_HELP:
            build_help_frame(app);
            break;
        case APP_STATE_EDIT:
            build_edit_frame(app);
            break;
        case APP_STATE_RUNNING:
            build_running_frame(app);
            break;
        case APP_STATE_EXIT:
        default:
            clear_frame(app, rgba(0, 0, 0, 255));
            break;
    }
}

static int render_graphics_frame(GraphicsApp *app) {
    RECT client_rect;
    D3D11_VIEWPORT viewport;
    FLOAT clear_color[4] = {0.015f, 0.02f, 0.025f, 1.0f};
    HRESULT result;

    if (!GetClientRect(app->window, &client_rect) ||
        client_rect.right <= client_rect.left ||
        client_rect.bottom <= client_rect.top) {
        return 1;
    }

    build_frame(app);
    ID3D11DeviceContext_UpdateSubresource(
        app->context,
        (ID3D11Resource *)app->frame_texture,
        0,
        NULL,
        app->pixels,
        GFX_FRAME_WIDTH * sizeof(uint32_t),
        0);

    memset(&viewport, 0, sizeof(viewport));
    viewport.Width = (FLOAT)(client_rect.right - client_rect.left);
    viewport.Height = (FLOAT)(client_rect.bottom - client_rect.top);
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;

    ID3D11DeviceContext_OMSetRenderTargets(app->context, 1, &app->render_target, NULL);
    ID3D11DeviceContext_RSSetViewports(app->context, 1, &viewport);
    ID3D11DeviceContext_ClearRenderTargetView(app->context, app->render_target, clear_color);
    ID3D11DeviceContext_IASetPrimitiveTopology(app->context, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(app->context, app->vertex_shader, NULL, 0);
    ID3D11DeviceContext_PSSetShader(app->context, app->pixel_shader, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(app->context, 0, 1, &app->frame_texture_view);
    ID3D11DeviceContext_PSSetSamplers(app->context, 0, 1, &app->frame_sampler);
    ID3D11DeviceContext_Draw(app->context, 3, 0);

    result = IDXGISwapChain_Present(app->swap_chain, 1, 0);
    if (FAILED(result)) {
        return 0;
    }

    ++app->frame_count;
    return 1;
}

static void update_window_title(GraphicsApp *app) {
    char title[256];
    DWORD now = GetTickCount();

    if (now - app->last_title_at < 500) {
        return;
    }

    snprintf(
        title,
        sizeof(title),
        "Console CGOL GFX - %s - %s - %lums - %d fps",
        app->adapter_name,
        app->simulation.paused ? "paused" : "running",
        (unsigned long)app->simulation.step_delay_ms,
        app->frame_count * 2);
    SetWindowTextA(app->window, title);
    app->frame_count = 0;
    app->last_title_at = now;
}

static void capture_saved_world(GraphicsApp *app) {
    copy_world_interior(&app->saved_world, &app->world);
}

static void clamp_graphics_camera(GraphicsApp *app) {
    clamp_camera(&app->camera, &app->world, gfx_visible_width(app), gfx_visible_height(app));
}

static void open_editor_with_seed(GraphicsApp *app, MapSeedType seed) {
    seed_map(&app->world, seed);
    capture_saved_world(app);
    center_camera(&app->camera, &app->world, gfx_visible_width(app), gfx_visible_height(app));
    reset_edit_cursor(&app->edit_cursor, &app->world);
    app->simulation.paused = 1;
    app->simulation.last_step_at = GetTickCount();
    app->app_state = APP_STATE_EDIT;
    show_action(app, "EDIT MAP");
}

static void start_simulation(GraphicsApp *app) {
    capture_saved_world(app);
    app->simulation.paused = 0;
    app->simulation.last_step_at = GetTickCount();
    app->app_state = APP_STATE_RUNNING;
    show_action(app, "RUNNING");
}

static void restore_saved_world(GraphicsApp *app) {
    copy_world_interior(&app->world, &app->saved_world);
    app->simulation.last_step_at = GetTickCount();
    reset_edit_cursor(&app->edit_cursor, &app->world);
    clamp_graphics_camera(app);
    show_action(app, "MAP RESET");
}

static void clamp_graphics_cursor(GraphicsApp *app) {
    if (app->edit_cursor.x < 1) app->edit_cursor.x = 1;
    if (app->edit_cursor.y < 1) app->edit_cursor.y = 1;
    if (app->edit_cursor.x > app->world.width - 2) app->edit_cursor.x = app->world.width - 2;
    if (app->edit_cursor.y > app->world.height - 2) app->edit_cursor.y = app->world.height - 2;
}

static void restart_random_world(GraphicsApp *app) {
    seed_random_map(&app->world);
    copy_world_interior(&app->saved_world, &app->world);
    reset_edit_cursor(&app->edit_cursor, &app->world);
    clamp_graphics_camera(app);
    app->simulation.last_step_at = GetTickCount();
    show_action(app, "NEW RANDOM MAP");
}

static int downscale_world_to_view(GraphicsApp *app) {
    int focus_x = app->camera.x + gfx_visible_width(app) / 2;
    int focus_y = app->camera.y + gfx_visible_height(app) / 2;
    int offset_x = 0;
    int offset_y = 0;
    int saved_offset_x = 0;
    int saved_offset_y = 0;
    World resized_world = {0};
    World resized_saved_world = {0};

    if (!create_shrunk_world_copy(
            &app->world,
            &resized_world,
            gfx_visible_width(app),
            gfx_visible_height(app),
            focus_x,
            focus_y,
            &offset_x,
            &offset_y)) {
        return 0;
    }

    if (!create_shrunk_world_copy(
            &app->saved_world,
            &resized_saved_world,
            gfx_visible_width(app),
            gfx_visible_height(app),
            focus_x,
            focus_y,
            &saved_offset_x,
            &saved_offset_y)) {
        free(resized_world.cells);
        return 0;
    }

    if (saved_offset_x != offset_x || saved_offset_y != offset_y) {
        free(resized_world.cells);
        free(resized_saved_world.cells);
        return 0;
    }

    if (resized_world.cells != NULL) {
        free(app->world.cells);
        app->world.cells = resized_world.cells;
        app->world.width = resized_world.width;
        app->world.height = resized_world.height;
    }

    if (resized_saved_world.cells != NULL) {
        free(app->saved_world.cells);
        app->saved_world.cells = resized_saved_world.cells;
        app->saved_world.width = resized_saved_world.width;
        app->saved_world.height = resized_saved_world.height;
    }

    app->camera.x += offset_x;
    app->camera.y += offset_y;
    app->edit_cursor.x += offset_x;
    app->edit_cursor.y += offset_y;
    clamp_graphics_camera(app);
    clamp_graphics_cursor(app);
    show_action(app, "WORLD SHRUNK");
    return 1;
}

static void set_cell_size(GraphicsApp *app, int cell_size) {
    int center_x = app->camera.x + gfx_visible_width(app) / 2;
    int center_y = app->camera.y + gfx_visible_height(app) / 2;

    if (cell_size < GFX_MIN_CELL_SIZE) {
        cell_size = GFX_MIN_CELL_SIZE;
    }
    if (cell_size > GFX_MAX_CELL_SIZE) {
        cell_size = GFX_MAX_CELL_SIZE;
    }
    if (cell_size == app->cell_size) {
        return;
    }

    app->cell_size = cell_size;
    app->camera.x = center_x - gfx_visible_width(app) / 2;
    app->camera.y = center_y - gfx_visible_height(app) / 2;
    clamp_graphics_camera(app);
    show_action(app, "ZOOM CHANGED");
}

static int key_is_menu_up(WPARAM key) {
    return key == VK_UP || key == 'W';
}

static int key_is_menu_down(WPARAM key) {
    return key == VK_DOWN || key == 'S';
}

static void move_selection(int *selection, int count, int delta) {
    *selection += delta;
    if (*selection < 0) {
        *selection = count - 1;
    } else if (*selection >= count) {
        *selection = 0;
    }
}

static void handle_menu_key(GraphicsApp *app, WPARAM key) {
    if (key_is_menu_up(key)) {
        move_selection(&app->main_menu_selected, GFX_MENU_COUNT, -1);
    } else if (key_is_menu_down(key)) {
        move_selection(&app->main_menu_selected, GFX_MENU_COUNT, 1);
    } else if (key == VK_RETURN) {
        if (app->main_menu_selected == 0) {
            open_editor_with_seed(app, MAP_SEED_DEMO);
        } else if (app->main_menu_selected == 1) {
            open_editor_with_seed(app, MAP_SEED_RANDOM);
        } else if (app->main_menu_selected == 2) {
            app->app_state = APP_STATE_PREGEN_MENU;
        } else if (app->main_menu_selected == 3) {
            app->app_state = APP_STATE_HELP;
        } else {
            PostQuitMessage(0);
        }
    }
    mark_dirty(app);
}

static void handle_pregen_key(GraphicsApp *app, WPARAM key) {
    int map_count = get_pregen_map_option_count();
    int option_count = map_count + 1;

    if (key_is_menu_up(key)) {
        move_selection(&app->pregen_menu_selected, option_count, -1);
    } else if (key_is_menu_down(key)) {
        move_selection(&app->pregen_menu_selected, option_count, 1);
    } else if (key == VK_ESCAPE) {
        app->app_state = APP_STATE_MENU;
    } else if (key == VK_RETURN) {
        if (app->pregen_menu_selected < map_count) {
            open_editor_with_seed(app, get_pregen_map_option_seed(app->pregen_menu_selected));
        } else {
            app->app_state = APP_STATE_MENU;
        }
    }
    mark_dirty(app);
}

static void move_camera_by_key(GraphicsApp *app, WPARAM key) {
    int step = (GetKeyState(VK_CONTROL) & 0x8000) ? FAST_CAMERA_STEP : CAMERA_STEP;
    int moved = 0;

    if (key == VK_LEFT) {
        app->camera.x -= step;
        moved = 1;
    } else if (key == VK_RIGHT) {
        app->camera.x += step;
        moved = 1;
    } else if (key == VK_UP) {
        app->camera.y -= step;
        moved = 1;
    } else if (key == VK_DOWN) {
        app->camera.y += step;
        moved = 1;
    }

    if (moved) {
        clamp_graphics_camera(app);
        mark_dirty(app);
    }
}

static void move_cursor_by_key(GraphicsApp *app, WPARAM key) {
    int moved = 0;

    if (key == 'A') {
        app->edit_cursor.x -= 1;
        moved = 1;
    } else if (key == 'D') {
        app->edit_cursor.x += 1;
        moved = 1;
    } else if (key == 'W') {
        app->edit_cursor.y -= 1;
        moved = 1;
    } else if (key == 'S') {
        app->edit_cursor.y += 1;
        moved = 1;
    }

    if (moved) {
        if (app->edit_cursor.x < 1) app->edit_cursor.x = 1;
        if (app->edit_cursor.y < 1) app->edit_cursor.y = 1;
        if (app->edit_cursor.x > app->world.width - 2) app->edit_cursor.x = app->world.width - 2;
        if (app->edit_cursor.y > app->world.height - 2) app->edit_cursor.y = app->world.height - 2;
        app->edit_cursor.visible = 1;
        app->edit_cursor.last_blink_at = GetTickCount();
        mark_dirty(app);
    }
}

static int control_down(void) {
    return (GetKeyState(VK_CONTROL) & 0x8000) != 0;
}

static int pattern_index_from_key(WPARAM key) {
    if (key >= '0' && key <= '9') {
        return (int)(key - '0');
    }
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) {
        return (int)(key - VK_NUMPAD0);
    }
    if (!control_down() && key == VK_OEM_PLUS) {
        return 1;
    }

    return -1;
}

static int select_pattern_from_key(GraphicsApp *app, WPARAM key) {
    int pattern_index = pattern_index_from_key(key);

    if (pattern_index < 0 || pattern_index >= EDIT_PATTERN_COUNT) {
        return 0;
    }

    app->edit_cursor.selected_pattern = pattern_index;
    app->edit_cursor.visible = 1;
    app->edit_cursor.last_blink_at = GetTickCount();
    show_action(app, get_edit_pattern(app->edit_cursor.selected_pattern)->name);
    return 1;
}

static void handle_common_game_key(GraphicsApp *app, WPARAM key) {
    if (key == 'H') {
        app->show_hud = !app->show_hud;
        mark_dirty(app);
    } else if (key == 'M') {
        app->show_minimap = !app->show_minimap;
        mark_dirty(app);
    } else if ((control_down() && key == VK_OEM_PLUS) || key == VK_ADD) {
        set_cell_size(app, app->cell_size + 1);
    } else if ((control_down() && key == VK_OEM_MINUS) || key == VK_SUBTRACT) {
        set_cell_size(app, app->cell_size - 1);
    } else if (key == 'C') {
        clear_map_interior(&app->world);
        show_action(app, "MAP CLEARED");
    } else if (key == 'F') {
        if (!downscale_world_to_view(app)) {
            show_action(app, "WORLD ALREADY SMALL");
        }
    } else {
        move_camera_by_key(app, key);
    }
}

static void handle_edit_key(GraphicsApp *app, WPARAM key) {
    if (select_pattern_from_key(app, key)) {
        return;
    }

    handle_common_game_key(app, key);
    move_cursor_by_key(app, key);

    if (key == VK_ESCAPE) {
        app->app_state = APP_STATE_MENU;
        mark_dirty(app);
    } else if (key == VK_RETURN) {
        start_simulation(app);
    } else if (key == 'R') {
        restore_saved_world(app);
    } else if (key == 'N') {
        restart_random_world(app);
    } else if (key == VK_SPACE) {
        stamp_edit_pattern(&app->world, app->edit_cursor.x, app->edit_cursor.y, app->edit_cursor.selected_pattern);
        mark_dirty(app);
    }
}

static void handle_running_key(GraphicsApp *app, WPARAM key) {
    handle_common_game_key(app, key);

    if (key == VK_ESCAPE) {
        app->simulation.paused = 1;
        app->app_state = APP_STATE_EDIT;
        show_action(app, "EDIT MODE");
    } else if (key == 'P' || key == VK_SPACE) {
        app->simulation.paused = !app->simulation.paused;
        app->simulation.last_step_at = GetTickCount();
        show_action(app, app->simulation.paused ? "PAUSED" : "RUNNING");
    } else if (key == 'R') {
        restore_saved_world(app);
    } else if (key == 'N') {
        restart_random_world(app);
        app->simulation.paused = 0;
    } else if (key == 'Q' || key == VK_PRIOR) {
        if (app->simulation.step_delay_ms > MIN_SIMULATION_DELAY_MS) {
            app->simulation.step_delay_ms -= SIMULATION_DELAY_STEP_MS;
            if (app->simulation.step_delay_ms < MIN_SIMULATION_DELAY_MS) {
                app->simulation.step_delay_ms = MIN_SIMULATION_DELAY_MS;
            }
            show_action(app, "SPEED UP");
        }
    } else if (key == 'E' || key == VK_NEXT) {
        if (app->simulation.step_delay_ms < MAX_SIMULATION_DELAY_MS) {
            app->simulation.step_delay_ms += SIMULATION_DELAY_STEP_MS;
            if (app->simulation.step_delay_ms > MAX_SIMULATION_DELAY_MS) {
                app->simulation.step_delay_ms = MAX_SIMULATION_DELAY_MS;
            }
            show_action(app, "SPEED DOWN");
        }
    }
}

static void handle_key_down(GraphicsApp *app, WPARAM key) {
    switch (app->app_state) {
        case APP_STATE_MENU:
            handle_menu_key(app, key);
            break;
        case APP_STATE_PREGEN_MENU:
            handle_pregen_key(app, key);
            break;
        case APP_STATE_HELP:
            if (key == VK_ESCAPE || key == VK_RETURN) {
                app->app_state = APP_STATE_MENU;
                mark_dirty(app);
            }
            break;
        case APP_STATE_EDIT:
            handle_edit_key(app, key);
            break;
        case APP_STATE_RUNNING:
            handle_running_key(app, key);
            break;
        case APP_STATE_EXIT:
        default:
            break;
    }
}

static int frame_to_world(GraphicsApp *app, LPARAM l_param, int *world_x, int *world_y) {
    RECT client_rect;
    int client_width;
    int client_height;
    int mouse_x = GET_X_LPARAM(l_param);
    int mouse_y = GET_Y_LPARAM(l_param);
    int frame_x;
    int frame_y;

    if (!GetClientRect(app->window, &client_rect)) {
        return 0;
    }

    client_width = client_rect.right - client_rect.left;
    client_height = client_rect.bottom - client_rect.top;
    if (client_width <= 0 || client_height <= 0) {
        return 0;
    }

    frame_x = (mouse_x * GFX_FRAME_WIDTH) / client_width;
    frame_y = (mouse_y * GFX_FRAME_HEIGHT) / client_height;
    *world_x = app->camera.x + frame_x / app->cell_size;
    *world_y = app->camera.y + frame_y / app->cell_size;

    return *world_x > 0 && *world_x < app->world.width - 1 &&
           *world_y > 0 && *world_y < app->world.height - 1;
}

static void paint_cell_from_mouse(GraphicsApp *app, LPARAM l_param, char value) {
    int world_x;
    int world_y;

    if (app->app_state != APP_STATE_EDIT && app->app_state != APP_STATE_RUNNING) {
        return;
    }
    if (!frame_to_world(app, l_param, &world_x, &world_y)) {
        return;
    }

    if (app->app_state == APP_STATE_EDIT) {
        app->edit_cursor.x = world_x;
        app->edit_cursor.y = world_y;
        app->edit_cursor.visible = 1;
        app->edit_cursor.last_blink_at = GetTickCount();

        if (value == LIVE_CELL && app->edit_cursor.selected_pattern > 0) {
            stamp_edit_pattern(&app->world, world_x, world_y, app->edit_cursor.selected_pattern);
        } else {
            set_cell(&app->world, world_x, world_y, value);
        }
    } else {
        set_cell(&app->world, world_x, world_y, value);
    }

    mark_dirty(app);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w_param, LPARAM l_param) {
    GraphicsApp *app = (GraphicsApp *)GetWindowLongPtrA(window, GWLP_USERDATA);

    switch (message) {
        case WM_NCCREATE: {
            CREATESTRUCTA *create = (CREATESTRUCTA *)l_param;
            SetWindowLongPtrA(window, GWLP_USERDATA, (LONG_PTR)create->lpCreateParams);
            return TRUE;
        }
        case WM_SIZE:
            if (app != NULL && app->swap_chain != NULL && w_param != SIZE_MINIMIZED) {
                resize_swap_chain(app, LOWORD(l_param), HIWORD(l_param));
            }
            return 0;
        case WM_KEYDOWN:
            if (app != NULL) {
                handle_key_down(app, w_param);
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (app != NULL) {
                SetCapture(window);
                paint_cell_from_mouse(app, l_param, LIVE_CELL);
            }
            return 0;
        case WM_RBUTTONDOWN:
            if (app != NULL) {
                SetCapture(window);
                paint_cell_from_mouse(app, l_param, DEAD_CELL);
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            ReleaseCapture();
            return 0;
        case WM_MOUSEMOVE:
            if (app != NULL && (w_param & MK_LBUTTON)) {
                paint_cell_from_mouse(app, l_param, LIVE_CELL);
            } else if (app != NULL && (w_param & MK_RBUTTON)) {
                paint_cell_from_mouse(app, l_param, DEAD_CELL);
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            BeginPaint(window, &paint);
            EndPaint(window, &paint);
            if (app != NULL) {
                mark_dirty(app);
            }
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcA(window, message, w_param, l_param);
    }
}

static int create_app_window(GraphicsApp *app, HINSTANCE instance) {
    WNDCLASSA window_class;
    RECT window_rect = {0, 0, GFX_WINDOW_WIDTH, GFX_WINDOW_HEIGHT};

    memset(&window_class, 0, sizeof(window_class));
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursor(NULL, IDC_ARROW);
    window_class.lpszClassName = "ConsoleCGOLGraphicsWindow";

    if (!RegisterClassA(&window_class)) {
        return 0;
    }

    AdjustWindowRect(&window_rect, WS_OVERLAPPEDWINDOW, FALSE);
    app->window = CreateWindowExA(
        0,
        window_class.lpszClassName,
        "Console CGOL GFX",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        window_rect.right - window_rect.left,
        window_rect.bottom - window_rect.top,
        NULL,
        NULL,
        instance,
        app);

    if (app->window == NULL) {
        return 0;
    }

    ShowWindow(app->window, SW_SHOWNORMAL);
    SetForegroundWindow(app->window);
    UpdateWindow(app->window);
    return 1;
}

static void update_edit_blink(GraphicsApp *app) {
    int was_visible = app->edit_cursor.visible;

    if (app->app_state != APP_STATE_EDIT) {
        return;
    }

    update_cursor_blink(&app->edit_cursor);
    if (was_visible != app->edit_cursor.visible) {
        mark_dirty(app);
    }
}

static int run_graphics_app(GraphicsApp *app) {
    MSG message;

    while (app->running) {
        while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                app->running = 0;
                break;
            }

            TranslateMessage(&message);
            DispatchMessageA(&message);
        }

        if (!app->running) {
            break;
        }

        update_edit_blink(app);
        if (action_message_active(app)) {
            mark_dirty(app);
        } else if (app->action_message.text[0] != '\0') {
            app->action_message.text[0] = '\0';
            mark_dirty(app);
        }

        if (app->app_state == APP_STATE_RUNNING &&
            !app->simulation.paused &&
            GetTickCount() - app->simulation.last_step_at >= app->simulation.step_delay_ms) {
            if (!step_simulation(&app->world)) {
                show_error("Simulation failed", "Failed to allocate the next simulation generation.");
                return 0;
            }
            app->simulation.last_step_at = GetTickCount();
            mark_dirty(app);
        }

        if (app->dirty) {
            if (!render_graphics_frame(app)) {
                show_error("Direct3D failed", "The graphics device could not present the frame.");
                return 0;
            }
            app->dirty = 0;
        } else {
            Sleep(1);
        }

        update_window_title(app);
    }

    return 1;
}

int main(void) {
    GraphicsApp app;
    HINSTANCE instance = GetModuleHandleA(NULL);

    SetProcessDPIAware();
    srand((unsigned int)time(NULL));
    memset(&app, 0, sizeof(app));
    app.cell_size = GFX_INITIAL_CELL_SIZE;

    if (!initialize_life(&app)) {
        cleanup_graphics_app(&app);
        show_error("Startup failed", "Failed to initialize the Life world.");
        return 1;
    }

    if (!create_app_window(&app, instance)) {
        cleanup_graphics_app(&app);
        show_error("Startup failed", "Failed to create the graphics window.");
        return 1;
    }

    if (!initialize_d3d(&app)) {
        cleanup_graphics_app(&app);
        show_error("Startup failed", "Failed to initialize Direct3D 11.");
        return 1;
    }

    run_graphics_app(&app);
    cleanup_graphics_app(&app);
    return 0;
}
