/*
 * Closest Pair of Points Finder
 * Native Win32 GUI, C11.  Build instructions are in README.md.
 */
#define WIN32_LEAN_AND_MEAN
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>

#define MAX_POINTS 1000
#define PANEL_W 300
#define CANVAS_PAD 18
#define CANVAS_HEADER_H 48
#define PLOT_MARGIN 20

/* Control IDs */
#define IDC_GEN_BTN 1
#define IDC_BRUTE_BTN 2
#define IDC_DIVIDE_BTN 3
#define IDC_COMPARE_BTN 4
#define IDC_CLEAR_BTN 5
#define IDC_COUNT_EDIT 101

/* Modern Slate + Alabaster Color Palette */
#define CLR_SIDEBAR_BG RGB(15, 23, 42)     /* #0F172A */
#define CLR_CARD_BG RGB(30, 41, 59)        /* #1E293B */
#define CLR_CARD_BORDER RGB(51, 65, 85)    /* #334155 */
#define CLR_INPUT_BG RGB(15, 23, 42)       /* #0F172A */
#define CLR_TEXT_LIGHT RGB(248, 250, 252)  /* #F8FAFC */
#define CLR_TEXT_MUTED RGB(148, 163, 184)  /* #94A3B8 */
#define CLR_TEXT_DIM RGB(100, 116, 139)    /* #64748B */

#define CLR_ACCENT_BLUE RGB(59, 130, 246)  /* #3B82F6 */
#define CLR_ACCENT_BLUE_DK RGB(37, 99, 235)/* #2563EB */
#define CLR_ACCENT_INDIGO RGB(99, 102, 241)/* #6366F1 */
#define CLR_ACCENT_AMBER RGB(245, 158, 11) /* #F59E0B */
#define CLR_ACCENT_EMERALD RGB(16, 185, 129)/* #10B981 */
#define CLR_ACCENT_RED RGB(220, 38, 38)    /* #DC2626 */
#define CLR_ACCENT_RED_LT RGB(239, 68, 68) /* #EF4444 */
#define CLR_HALO_OUTER RGB(254, 226, 226)  /* #FEE2E2 */
#define CLR_HALO_INNER RGB(254, 202, 202)  /* #FECACA */

#define CLR_CANVAS_BG RGB(241, 245, 249)   /* #F1F5F9 */
#define CLR_PLOT_BG RGB(255, 255, 255)     /* #FFFFFF */
#define CLR_PLOT_BORDER RGB(203, 213, 225) /* #CBD5E1 */
#define CLR_GRID_MINOR RGB(238, 242, 246)  /* #EEF2F6 */
#define CLR_GRID_MAJOR RGB(226, 232, 240)  /* #E2E8F0 */
#define CLR_CANVAS_TITLE RGB(15, 23, 42)   /* #0F172A */
#define CLR_CANVAS_SUB RGB(100, 116, 139)  /* #64748B */

typedef struct {
  double x, y;
  int id;    /* Stable input identity. */
  int xRank; /* Position in the initial x-sorted order. */
} Point;
typedef struct {
  Point a, b;
  double distance;
  int valid;
} Pair;
typedef enum { NONE, BRUTE, DIVIDE } Algorithm;
typedef enum { STATUS_INFO, STATUS_OK, STATUS_WARN, STATUS_ERR } StatusKind;

#ifndef CLOSEST_PAIR_TEST
static Point points[MAX_POINTS];
static int pointCount = 0;
static Pair closest = {0};
static Algorithm selected = NONE;
static double bruteMs = -1.0, divideMs = -1.0;
static double medianX = 0.0;
static int hasMedian = 0;
static char statusMsg[256] = "Click the canvas or generate points to begin.";
static StatusKind statusKind = STATUS_INFO;
static int hoverX = 0, hoverY = 0, hoveringCanvas = 0;
static int hoveredBtnId = 0;
static int pressedBtnId = 0;

static HWND hEditCount, hBtnGen, hBtnBrute, hBtnDivide, hBtnCompare, hBtnClear;
static HBRUSH hBrInput = NULL;
static HFONT fTitle = NULL, fSub = NULL, fSection = NULL, fBody = NULL;
static HFONT fBodyBold = NULL, fSmall = NULL, fMetric = NULL, fMono = NULL;
static WNDPROC origBtnProc = NULL;
static LARGE_INTEGER performanceFrequency;
#endif

static double dist(Point a, Point b) {
  double dx = a.x - b.x, dy = a.y - b.y;
  return sqrt(dx * dx + dy * dy);
}
static Pair invalidPair(void) {
  Pair p = {{0, 0, 0, 0}, {0, 0, 0, 0}, 1e300, 0};
  return p;
}
static Pair better(Pair a, Pair b) {
  return (!a.valid || (b.valid && b.distance < a.distance)) ? b : a;
}
static Pair makePair(Point a, Point b) {
  Pair p = {a, b, dist(a, b), 1};
  return p;
}
static int distancesMatch(double a, double b) {
  double scale = fmax(1.0, fmax(fabs(a), fabs(b)));
  return fabs(a - b) <= 1e-9 * scale;
}

static Pair bruteForce(const Point *p, int n) {
  Pair best = invalidPair();
  int i, j;
  for (i = 0; i < n; ++i)
    for (j = i + 1; j < n; ++j)
      best = better(best, makePair(p[i], p[j]));
  return best;
}
static int cmpX(const void *a, const void *b) {
  const Point *p = a, *q = b;
  if (p->x != q->x)
    return (p->x > q->x) - (p->x < q->x);
  if (p->y != q->y)
    return (p->y > q->y) - (p->y < q->y);
  return (p->id > q->id) - (p->id < q->id);
}
static int cmpY(const void *a, const void *b) {
  const Point *p = a, *q = b;
  if (p->y != q->y)
    return (p->y > q->y) - (p->y < q->y);
  if (p->x != q->x)
    return (p->x > q->x) - (p->x < q->x);
  return (p->id > q->id) - (p->id < q->id);
}
/* px and py are respectively sorted by x and y.  Maintaining both orders
   avoids re-sorting the strip at every recursive level: O(n log n). */
static Pair divideRec(const Point *px, const Point *py, int n) {
  Point *leftY, *rightY, *strip;
  Pair left, right, best;
  double midX;
  int mid, i, j, li = 0, ri = 0, count = 0, middleRank;
  if (n <= 3)
    return bruteForce(px, n);
  mid = n / 2;
  midX = px[mid].x;
  middleRank = px[mid].xRank;
  leftY = malloc((size_t)mid * sizeof(*leftY));
  rightY = malloc((size_t)(n - mid) * sizeof(*rightY));
  if (!leftY || !rightY) {
    free(leftY);
    free(rightY);
    return bruteForce(px, n);
  }
  /* xRank is a unique x-order identity, so py gets precisely px's two subsets.
   */
  for (i = 0; i < n; ++i) {
    if (py[i].xRank < middleRank)
      leftY[li++] = py[i];
    else
      rightY[ri++] = py[i];
  }
  if (li != mid || ri != n - mid) {
    free(leftY);
    free(rightY);
    return bruteForce(px, n);
  }
  left = divideRec(px, leftY, mid);
  right = divideRec(px + mid, rightY, n - mid);
  best = better(left, right);
  strip = malloc((size_t)n * sizeof(*strip));
  if (!strip) {
    /* Allocation failure must not suppress cross-partition candidates. */
    free(leftY);
    free(rightY);
    return bruteForce(px, n);
  }
  for (i = 0; i < n; ++i)
    if (fabs(py[i].x - midX) < best.distance)
      strip[count++] = py[i];
  for (i = 0; i < count; ++i)
    for (j = i + 1; j < count && strip[j].y - strip[i].y < best.distance; ++j)
      best = better(best, makePair(strip[i], strip[j]));
  free(strip);
  free(leftY);
  free(rightY);
  return best;
}
static Pair divideConquer(const Point *source, int n) {
  Point *px, *py;
  int *rankById;
  Pair result;
  int i;
  if (n < 2)
    return invalidPair();
  px = malloc((size_t)n * sizeof(*px));
  py = malloc((size_t)n * sizeof(*py));
  rankById = malloc((size_t)n * sizeof(*rankById));
  if (!px || !py || !rankById) {
    free(px);
    free(py);
    free(rankById);
    return invalidPair();
  }
  for (i = 0; i < n; ++i) {
    px[i] = source[i];
    py[i] = source[i];
    px[i].id = py[i].id = i;
  }
  qsort(px, (size_t)n, sizeof(*px), cmpX);
  for (i = 0; i < n; ++i) {
    px[i].xRank = i;
    rankById[px[i].id] = i;
  }
  qsort(py, (size_t)n, sizeof(*py), cmpY);
  for (i = 0; i < n; ++i)
    py[i].xRank = rankById[py[i].id];
  result = divideRec(px, py, n);
  free(px);
  free(py);
  free(rankById);
  return result;
}

#ifndef CLOSEST_PAIR_TEST
static void initTiming(void) {
  QueryPerformanceFrequency(&performanceFrequency);
}
static double nowMs(void) {
  LARGE_INTEGER counter;
  if (performanceFrequency.QuadPart == 0)
    initTiming();
  if (performanceFrequency.QuadPart == 0 || !QueryPerformanceCounter(&counter))
    return 0.0;
  return 1000.0 * (double)counter.QuadPart /
         (double)performanceFrequency.QuadPart;
}

static void computeMedianX(void) {
  Point *copy;
  int i;
  hasMedian = 0;
  if (pointCount < 4)
    return;
  copy = malloc((size_t)pointCount * sizeof(*copy));
  if (!copy)
    return;
  for (i = 0; i < pointCount; ++i)
    copy[i] = points[i];
  qsort(copy, (size_t)pointCount, sizeof(*copy), cmpX);
  medianX = copy[pointCount / 2].x;
  hasMedian = 1;
  free(copy);
}

static RECT getPlotRect(const RECT *client) {
  RECT pr;
  pr.left = PANEL_W + CANVAS_PAD;
  pr.top = CANVAS_PAD + CANVAS_HEADER_H;
  pr.right = client->right - CANVAS_PAD;
  pr.bottom = client->bottom - CANVAS_PAD;
  if (pr.right < pr.left + 80)
    pr.right = pr.left + 80;
  if (pr.bottom < pr.top + 80)
    pr.bottom = pr.top + 80;
  return pr;
}

static void setStatus(const char *message, StatusKind kind) {
  strncpy(statusMsg, message, sizeof(statusMsg) - 1);
  statusMsg[sizeof(statusMsg) - 1] = '\0';
  statusKind = kind;
}

static void fillRoundRect(HDC dc, RECT r, int radius, COLORREF fill,
                          COLORREF border, int borderW) {
  HBRUSH br = CreateSolidBrush(fill);
  HPEN pen = borderW > 0 ? CreatePen(PS_SOLID, borderW, border)
                         : (HPEN)GetStockObject(NULL_PEN);
  HGDIOBJ oldB = SelectObject(dc, br);
  HGDIOBJ oldP = SelectObject(dc, pen);
  RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
  SelectObject(dc, oldB);
  SelectObject(dc, oldP);
  DeleteObject(br);
  if (borderW > 0)
    DeleteObject(pen);
}

static void drawLabel(HDC dc, HFONT font, RECT r, const char *text,
                      COLORREF color, UINT flags) {
  HFONT oldF = (HFONT)SelectObject(dc, font);
  COLORREF oldC = SetTextColor(dc, color);
  int oldM = SetBkMode(dc, TRANSPARENT);
  DrawTextA(dc, text, -1, &r, flags);
  SetBkMode(dc, oldM);
  SetTextColor(dc, oldC);
  SelectObject(dc, oldF);
}

static void drawDot(HDC dc, int cx, int cy, int r, COLORREF fill,
                    COLORREF border, int borderW) {
  HBRUSH br = CreateSolidBrush(fill);
  HPEN pen = borderW > 0 ? CreatePen(PS_SOLID, borderW, border)
                         : (HPEN)GetStockObject(NULL_PEN);
  HGDIOBJ oldB = SelectObject(dc, br);
  HGDIOBJ oldP = SelectObject(dc, pen);
  Ellipse(dc, cx - r, cy - r, cx + r + 1, cy + r + 1);
  SelectObject(dc, oldB);
  SelectObject(dc, oldP);
  DeleteObject(br);
  if (borderW > 0)
    DeleteObject(pen);
}

static void run(HWND hwnd, Algorithm a) {
  double t;
  char msg[192];
  if (pointCount < 2) {
    setStatus("Add at least two points before running an algorithm.",
              STATUS_WARN);
    InvalidateRect(hwnd, NULL, FALSE);
    return;
  }
  t = nowMs();
  closest = (a == BRUTE) ? bruteForce(points, pointCount)
                         : divideConquer(points, pointCount);
  t = nowMs() - t;
  selected = a;
  if (!closest.valid) {
    setStatus("Algorithm could not allocate required memory.", STATUS_ERR);
    InvalidateRect(hwnd, NULL, FALSE);
    return;
  }
  if (a == BRUTE) {
    bruteMs = t;
    hasMedian = 0;
  } else {
    divideMs = t;
    computeMedianX();
  }
  sprintf(msg, "%s completed in %.4f ms. Closest distance: %.2f px.",
          a == BRUTE ? "Brute Force" : "Divide & Conquer", t, closest.distance);
  setStatus(msg, STATUS_OK);
  InvalidateRect(hwnd, NULL, FALSE);
}

static void compare(HWND hwnd) {
  double t;
  char msg[240];
  Pair bruteResult, divideResult;
  if (pointCount < 2) {
    setStatus("Add at least two points to compare both algorithms.",
              STATUS_WARN);
    InvalidateRect(hwnd, NULL, FALSE);
    return;
  }
  t = nowMs();
  bruteResult = bruteForce(points, pointCount);
  bruteMs = nowMs() - t;
  t = nowMs();
  divideResult = divideConquer(points, pointCount);
  divideMs = nowMs() - t;
  if (!bruteResult.valid || !divideResult.valid) {
    setStatus("Comparison failed: insufficient memory.", STATUS_ERR);
    InvalidateRect(hwnd, NULL, FALSE);
    return;
  }
  if (!distancesMatch(bruteResult.distance, divideResult.distance)) {
    closest = bruteResult;
    selected = BRUTE;
    hasMedian = 0;
    sprintf(msg, "Mismatch! Brute %.6g vs Divide %.6g", bruteResult.distance,
            divideResult.distance);
    setStatus(msg, STATUS_ERR);
    InvalidateRect(hwnd, NULL, FALSE);
    return;
  }
  closest = divideResult;
  selected = DIVIDE;
  computeMedianX();
  if (divideMs > 0.0)
    sprintf(msg, "Verified match! Divide & Conquer is %.2fx faster.",
            bruteMs / divideMs);
  else
    sprintf(msg, "Verified match! Closest distance: %.2f px.",
            closest.distance);
  setStatus(msg, STATUS_OK);
  InvalidateRect(hwnd, NULL, FALSE);
}

static void generatePoints(HWND hwnd) {
  char text[32];
  int n, w, h, i;
  RECT client, plot;
  GetWindowTextA(hEditCount, text, (int)sizeof(text));
  n = atoi(text);
  if (n < 2 || n > MAX_POINTS) {
    setStatus("Enter a point count between 2 and 1000.", STATUS_WARN);
    InvalidateRect(hwnd, NULL, FALSE);
    return;
  }
  GetClientRect(hwnd, &client);
  plot = getPlotRect(&client);
  w = (plot.right - plot.left) - 2 * PLOT_MARGIN;
  h = (plot.bottom - plot.top) - 2 * PLOT_MARGIN;
  for (i = 0; i < n; ++i) {
    points[i].x = (double)(plot.left + PLOT_MARGIN + rand() % (w > 1 ? w : 2));
    points[i].y = (double)(plot.top + PLOT_MARGIN + rand() % (h > 1 ? h : 2));
    points[i].id = i;
    points[i].xRank = 0;
  }
  pointCount = n;
  closest.valid = 0;
  selected = NONE;
  hasMedian = 0;
  bruteMs = divideMs = -1.0;
  setStatus("Dataset generated. Run an algorithm or compare both.",
            STATUS_INFO);
  InvalidateRect(hwnd, NULL, FALSE);
}

static void createFonts(void) {
  fTitle = CreateFontA(-22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
  fSub = CreateFontA(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                     CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
  fSection = CreateFontA(-11, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                         "Segoe UI");
  fBody = CreateFontA(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                      CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
  fBodyBold = CreateFontA(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                          "Segoe UI");
  fSmall = CreateFontA(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
  fMetric = CreateFontA(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                        "Consolas");
  fMono = CreateFontA(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                      CLEARTYPE_QUALITY, DEFAULT_PITCH, "Consolas");
}

static void destroyFonts(void) {
  HFONT *fonts[] = {&fTitle,    &fSub,   &fSection, &fBody,
                    &fBodyBold, &fSmall, &fMetric,  &fMono};
  size_t i;
  for (i = 0; i < sizeof(fonts) / sizeof(fonts[0]); ++i) {
    if (*fonts[i]) {
      DeleteObject(*fonts[i]);
      *fonts[i] = NULL;
    }
  }
}

static void paintButton(LPDRAWITEMSTRUCT dis) {
  HDC dc = dis->hDC;
  RECT rc = dis->rcItem;
  int id = (int)dis->CtlID;
  int hovered = (hoveredBtnId == id);
  int pressed = (pressedBtnId == id) || ((dis->itemState & ODS_SELECTED) != 0);
  COLORREF bg, border, fg, tagBg, tagFg;
  const char *label = "";
  const char *tag = NULL;
  int hasAccentBar = 0;
  COLORREF accentColor = CLR_ACCENT_BLUE;
  HBRUSH parentBr = CreateSolidBrush(CLR_CARD_BG);
  FillRect(dc, &rc, parentBr);
  DeleteObject(parentBr);

  fg = CLR_TEXT_LIGHT;
  border = CLR_CARD_BORDER;
  tagBg = RGB(51, 65, 85);
  tagFg = CLR_TEXT_MUTED;

  switch (id) {
  case IDC_GEN_BTN:
    bg = pressed ? RGB(29, 78, 216)
                 : (hovered ? RGB(59, 130, 246) : CLR_ACCENT_BLUE_DK);
    border = bg;
    label = "Generate Points";
    break;
  case IDC_BRUTE_BTN:
    bg = pressed ? RGB(23, 32, 48)
                 : (hovered ? RGB(51, 65, 85) : RGB(39, 51, 70));
    border = (selected == BRUTE) ? CLR_ACCENT_AMBER : RGB(71, 85, 105);
    label = "Run Brute Force";
    tag = "O(n^2)";
    tagBg = RGB(69, 48, 22);
    tagFg = RGB(251, 191, 36);
    hasAccentBar = 1;
    accentColor = CLR_ACCENT_AMBER;
    break;
  case IDC_DIVIDE_BTN:
    bg = pressed ? RGB(23, 32, 48)
                 : (hovered ? RGB(51, 65, 85) : RGB(39, 51, 70));
    border = (selected == DIVIDE) ? CLR_ACCENT_EMERALD : RGB(71, 85, 105);
    label = "Divide & Conquer";
    tag = "O(n log n)";
    tagBg = RGB(14, 58, 48);
    tagFg = RGB(52, 211, 153);
    hasAccentBar = 1;
    accentColor = CLR_ACCENT_EMERALD;
    break;
  case IDC_COMPARE_BTN:
    bg = pressed ? RGB(67, 56, 202)
                 : (hovered ? RGB(109, 112, 246) : RGB(79, 70, 229));
    border = bg;
    label = "Compare & Verify";
    break;
  case IDC_CLEAR_BTN:
  default:
    bg = pressed ? RGB(127, 29, 29)
                 : (hovered ? RGB(69, 26, 26) : RGB(30, 41, 59));
    border = hovered ? RGB(239, 68, 68) : RGB(71, 85, 105);
    fg = hovered ? RGB(254, 202, 202) : CLR_TEXT_MUTED;
    label = "Clear Canvas";
    break;
  }

  fillRoundRect(dc, rc, 8, bg, border, 1);

  if (hasAccentBar) {
    RECT bar = {rc.left + 1, rc.top + 8, rc.left + 5, rc.bottom - 8};
    HBRUSH ab = CreateSolidBrush(accentColor);
    FillRect(dc, &bar, ab);
    DeleteObject(ab);
  }

  if (tag) {
    RECT tr = {rc.left + 14, rc.top, rc.right - 76, rc.bottom};
    RECT badge = {rc.right - 72, rc.top + 8, rc.right - 8, rc.bottom - 8};
    drawLabel(dc, fBodyBold, tr, label, fg,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    fillRoundRect(dc, badge, 6, tagBg, tagBg, 0);
    drawLabel(dc, fSmall, badge, tag, tagFg,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  } else {
    drawLabel(dc, fBodyBold, rc, label, fg,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }
}

static LRESULT CALLBACK btnSubclassProc(HWND hwnd, UINT m, WPARAM w, LPARAM l) {
  int id = GetDlgCtrlID(hwnd);
  switch (m) {
  case WM_MOUSEMOVE:
    if (hoveredBtnId != id) {
      TRACKMOUSEEVENT tme;
      hoveredBtnId = id;
      tme.cbSize = sizeof(tme);
      tme.dwFlags = TME_LEAVE;
      tme.hwndTrack = hwnd;
      tme.dwHoverTime = 0;
      TrackMouseEvent(&tme);
      InvalidateRect(hwnd, NULL, FALSE);
    }
    SetCursor(LoadCursor(NULL, IDC_HAND));
    return 0;
  case WM_MOUSELEAVE:
    if (hoveredBtnId == id)
      hoveredBtnId = 0;
    if (pressedBtnId == id)
      pressedBtnId = 0;
    InvalidateRect(hwnd, NULL, FALSE);
    return 0;
  case WM_LBUTTONDOWN:
    pressedBtnId = id;
    InvalidateRect(hwnd, NULL, FALSE);
    break;
  case WM_LBUTTONUP:
    pressedBtnId = 0;
    InvalidateRect(hwnd, NULL, FALSE);
    break;
  }
  return CallWindowProcA(origBtnProc, hwnd, m, w, l);
}

static void drawSidebar(HDC dc, const RECT *client) {
  RECT sb = {0, 0, PANEL_W, client->bottom};
  HBRUSH sbBr = CreateSolidBrush(CLR_SIDEBAR_BG);
  HBRUSH acBr;
  RECT accent, card1, card2, card3, statusCard;
  RECT r, barBg, barFill;
  char buf[96];
  int maxH = client->bottom;
  COLORREF dotClr;

  FillRect(dc, &sb, sbBr);
  DeleteObject(sbBr);

  /* Header */
  accent.left = 20;
  accent.top = 22;
  accent.right = 24;
  accent.bottom = 58;
  acBr = CreateSolidBrush(CLR_ACCENT_BLUE);
  FillRect(dc, &accent, acBr);
  DeleteObject(acBr);

  r = (RECT){34, 18, PANEL_W - 18, 44};
  drawLabel(dc, fTitle, r, "Closest Pair", CLR_TEXT_LIGHT,
            DT_LEFT | DT_SINGLELINE);
  r = (RECT){35, 43, PANEL_W - 18, 62};
  drawLabel(dc, fSub, r, "Computational Geometry Studio", CLR_TEXT_MUTED,
            DT_LEFT | DT_SINGLELINE);

  /* Card 1: Dataset */
  card1 = (RECT){16, 74, PANEL_W - 16, 198};
  fillRoundRect(dc, card1, 12, CLR_CARD_BG, CLR_CARD_BORDER, 1);

  r = (RECT){30, 84, PANEL_W - 30, 100};
  drawLabel(dc, fSection, r, "DATASET", CLR_TEXT_DIM, DT_LEFT | DT_SINGLELINE);

  sprintf(buf, "%d / %d", pointCount, MAX_POINTS);
  r = (RECT){30, 83, PANEL_W - 30, 101};
  drawLabel(dc, fMono, r, buf, CLR_ACCENT_BLUE, DT_RIGHT | DT_SINGLELINE);

  /* Capacity progress bar */
  barBg = (RECT){30, 105, PANEL_W - 30, 110};
  fillRoundRect(dc, barBg, 4, RGB(15, 23, 42), RGB(15, 23, 42), 0);
  if (pointCount > 0) {
    int fillW =
        (int)((double)(barBg.right - barBg.left) * pointCount / MAX_POINTS);
    if (fillW < 4)
      fillW = 4;
    barFill = (RECT){barBg.left, barBg.top, barBg.left + fillW, barBg.bottom};
    fillRoundRect(dc, barFill, 4, CLR_ACCENT_BLUE, CLR_ACCENT_BLUE, 0);
  }

  r = (RECT){30, 121, 186, 145};
  drawLabel(dc, fBody, r, "Random points (2-1000)", CLR_TEXT_MUTED,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  /* Input box border frame */
  r = (RECT){194, 119, PANEL_W - 30, 147};
  fillRoundRect(dc, r, 6, CLR_INPUT_BG, CLR_CARD_BORDER, 1);

  /* Card 2: Algorithms */
  card2 = (RECT){16, 210, PANEL_W - 16, 408};
  fillRoundRect(dc, card2, 12, CLR_CARD_BG, CLR_CARD_BORDER, 1);
  r = (RECT){30, 220, PANEL_W - 30, 236};
  drawLabel(dc, fSection, r, "ALGORITHMS", CLR_TEXT_DIM,
            DT_LEFT | DT_SINGLELINE);

  /* Card 3: Results / Metrics */
  card3 = (RECT){16, 420, PANEL_W - 16, 568};
  if (card3.bottom > maxH - 80)
    card3.bottom = maxH - 80;
  if (card3.bottom > card3.top + 40) {
    int y;
    fillRoundRect(dc, card3, 12, CLR_CARD_BG, CLR_CARD_BORDER, 1);
    r = (RECT){30, card3.top + 10, PANEL_W - 30, card3.top + 26};
    drawLabel(dc, fSection, r, "PERFORMANCE", CLR_TEXT_DIM,
              DT_LEFT | DT_SINGLELINE);

    /* Min Distance */
    y = card3.top + 30;
    r = (RECT){30, y, PANEL_W - 120, y + 20};
    drawLabel(dc, fSmall, r, "Min Distance", CLR_TEXT_MUTED,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (closest.valid)
      sprintf(buf, "%.2f px", closest.distance);
    else
      strcpy(buf, "--");
    r = (RECT){130, y, PANEL_W - 30, y + 20};
    drawLabel(dc, fMetric, r, buf,
              closest.valid ? CLR_ACCENT_RED_LT : CLR_TEXT_DIM,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    /* Brute Force ms */
    y += 24;
    r = (RECT){30, y, PANEL_W - 120, y + 20};
    drawLabel(dc, fSmall, r, "Brute Force", CLR_TEXT_MUTED,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (bruteMs >= 0.0)
      sprintf(buf, "%.4f ms", bruteMs);
    else
      strcpy(buf, "--");
    r = (RECT){130, y, PANEL_W - 30, y + 20};
    drawLabel(dc, fMono, r, buf,
              bruteMs >= 0.0 ? RGB(251, 191, 36) : CLR_TEXT_DIM,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    /* Divide & Conquer ms */
    y += 21;
    r = (RECT){30, y, PANEL_W - 120, y + 20};
    drawLabel(dc, fSmall, r, "Divide & Conquer", CLR_TEXT_MUTED,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (divideMs >= 0.0)
      sprintf(buf, "%.4f ms", divideMs);
    else
      strcpy(buf, "--");
    r = (RECT){130, y, PANEL_W - 30, y + 20};
    drawLabel(dc, fMono, r, buf,
              divideMs >= 0.0 ? RGB(52, 211, 153) : CLR_TEXT_DIM,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    /* Speedup */
    y += 21;
    r = (RECT){30, y, PANEL_W - 120, y + 20};
    drawLabel(dc, fSmall, r, "Speedup", CLR_TEXT_MUTED,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (bruteMs >= 0.0 && divideMs > 0.0)
      sprintf(buf, "%.2fx", bruteMs / divideMs);
    else
      strcpy(buf, "--");
    r = (RECT){130, y, PANEL_W - 30, y + 20};
    drawLabel(dc, fMetric, r, buf,
              (bruteMs >= 0.0 && divideMs > 0.0) ? CLR_ACCENT_EMERALD
                                                 : CLR_TEXT_DIM,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    /* Comparison mini bars when both runtimes are available */
    if (bruteMs >= 0.0 && divideMs >= 0.0 && card3.bottom >= y + 48) {
      double maxT = fmax(bruteMs, divideMs);
      int barMaxW = PANEL_W - 60;
      if (maxT <= 0.0)
        maxT = 1.0;
      y += 26;
      barBg = (RECT){30, y, 30 + barMaxW, y + 6};
      fillRoundRect(dc, barBg, 3, RGB(15, 23, 42), RGB(15, 23, 42), 0);
      barFill = (RECT){30, y, 30 + (int)(barMaxW * (bruteMs / maxT)), y + 6};
      if (barFill.right < barFill.left + 4)
        barFill.right = barFill.left + 4;
      fillRoundRect(dc, barFill, 3, CLR_ACCENT_AMBER, CLR_ACCENT_AMBER, 0);

      y += 10;
      barBg = (RECT){30, y, 30 + barMaxW, y + 6};
      fillRoundRect(dc, barBg, 3, RGB(15, 23, 42), RGB(15, 23, 42), 0);
      barFill = (RECT){30, y, 30 + (int)(barMaxW * (divideMs / maxT)), y + 6};
      if (barFill.right < barFill.left + 4)
        barFill.right = barFill.left + 4;
      fillRoundRect(dc, barFill, 3, CLR_ACCENT_EMERALD, CLR_ACCENT_EMERALD, 0);
    }
  }

  /* Bottom Status Pill */
  statusCard = (RECT){16, maxH - 68, PANEL_W - 16, maxH - 16};
  if (statusCard.top > 300) {
    switch (statusKind) {
    case STATUS_OK:
      dotClr = CLR_ACCENT_EMERALD;
      break;
    case STATUS_WARN:
      dotClr = CLR_ACCENT_AMBER;
      break;
    case STATUS_ERR:
      dotClr = CLR_ACCENT_RED_LT;
      break;
    default:
      dotClr = CLR_ACCENT_BLUE;
      break;
    }
    fillRoundRect(dc, statusCard, 10, CLR_CARD_BG, CLR_CARD_BORDER, 1);
    drawDot(dc, statusCard.left + 16, statusCard.top + 18, 4, dotClr, dotClr,
            0);
    r = (RECT){statusCard.left + 28, statusCard.top + 9, statusCard.right - 12,
               statusCard.bottom - 8};
    drawLabel(dc, fSmall, r, statusMsg, CLR_TEXT_LIGHT,
              DT_LEFT | DT_WORDBREAK | DT_VCENTER);
  }
}

static void drawCanvas(HDC dc, const RECT *client) {
  RECT rightBg = {PANEL_W, 0, client->right, client->bottom};
  RECT plot = getPlotRect(client);
  HBRUSH bgBr = CreateSolidBrush(CLR_CANVAS_BG);
  HPEN gridMinor, gridMajor, oldPen;
  int x, y, i, savedDC;
  RECT hdr, r;
  char buf[96];

  FillRect(dc, &rightBg, bgBr);
  DeleteObject(bgBr);

  /* Header Bar */
  hdr.left = plot.left;
  hdr.top = CANVAS_PAD;
  hdr.right = plot.right;
  hdr.bottom = plot.top - 8;

  r = (RECT){hdr.left, hdr.top + 2, hdr.left + 220, hdr.top + 26};
  drawLabel(dc, fBodyBold, r, "2D POINT PLANE", CLR_CANVAS_TITLE,
            DT_LEFT | DT_SINGLELINE);

  /* Legend */
  drawDot(dc, hdr.left + 5, hdr.top + 31, 4, CLR_ACCENT_BLUE_DK,
          CLR_ACCENT_BLUE_DK, 0);
  r = (RECT){hdr.left + 14, hdr.top + 23, hdr.left + 100, hdr.top + 39};
  drawLabel(dc, fSmall, r, "Input point", CLR_CANVAS_SUB,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  drawDot(dc, hdr.left + 94, hdr.top + 31, 4, CLR_ACCENT_RED_LT,
          CLR_ACCENT_RED_LT, 0);
  r = (RECT){hdr.left + 103, hdr.top + 23, hdr.left + 190, hdr.top + 39};
  drawLabel(dc, fSmall, r, "Closest pair", CLR_CANVAS_SUB,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  if (selected == DIVIDE && hasMedian) {
    HPEN lp = CreatePen(PS_DASH, 1, RGB(16, 185, 129));
    HGDIOBJ op = SelectObject(dc, lp);
    MoveToEx(dc, hdr.left + 188, hdr.top + 31, NULL);
    LineTo(dc, hdr.left + 206, hdr.top + 31);
    SelectObject(dc, op);
    DeleteObject(lp);
    r = (RECT){hdr.left + 212, hdr.top + 23, hdr.left + 295, hdr.top + 39};
    drawLabel(dc, fSmall, r, "Median split", CLR_CANVAS_SUB,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  }

  /* Live Coordinate Pill */
  if (hoveringCanvas)
    sprintf(buf, "x: %d   y: %d", (int)(hoverX - plot.left),
            (int)(hoverY - plot.top));
  else
    sprintf(buf, "Click canvas to add points");
  {
    RECT pill = {hdr.right - 178, hdr.top + 8, hdr.right, hdr.top + 34};
    fillRoundRect(dc, pill, 12, RGB(255, 255, 255), CLR_PLOT_BORDER, 1);
    drawLabel(dc, fMono, pill, buf,
              hoveringCanvas ? CLR_CANVAS_TITLE : CLR_CANVAS_SUB,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  /* Soft Drop Shadow behind plot frame */
  {
    RECT sh = {plot.left + 2, plot.top + 3, plot.right + 2, plot.bottom + 3};
    fillRoundRect(dc, sh, 12, RGB(226, 232, 240), RGB(226, 232, 240), 0);
  }

  /* Plot Card Background & Border */
  fillRoundRect(dc, plot, 12, CLR_PLOT_BG, CLR_PLOT_BORDER, 1);

  /* Clip drawing to inside of plot */
  savedDC = SaveDC(dc);
  IntersectClipRect(dc, plot.left + 1, plot.top + 1, plot.right - 1,
                    plot.bottom - 1);

  /* Subtle Drafting Grid */
  gridMinor = CreatePen(PS_SOLID, 1, CLR_GRID_MINOR);
  gridMajor = CreatePen(PS_SOLID, 1, CLR_GRID_MAJOR);
  oldPen = (HPEN)SelectObject(dc, gridMinor);
  for (x = plot.left + 40; x < plot.right; x += 40) {
    int major = ((x - plot.left) % 160 == 0);
    SelectObject(dc, major ? gridMajor : gridMinor);
    MoveToEx(dc, x, plot.top, NULL);
    LineTo(dc, x, plot.bottom);
  }
  for (y = plot.top + 40; y < plot.bottom; y += 40) {
    int major = ((y - plot.top) % 160 == 0);
    SelectObject(dc, major ? gridMajor : gridMinor);
    MoveToEx(dc, plot.left, y, NULL);
    LineTo(dc, plot.right, y);
  }
  SelectObject(dc, oldPen);
  DeleteObject(gridMinor);
  DeleteObject(gridMajor);

  /* Optional subtle median split line for Divide & Conquer */
  if (selected == DIVIDE && hasMedian && closest.valid) {
    int mx = (int)medianX;
    HPEN mp = CreatePen(PS_DASH, 1, RGB(16, 185, 129));
    HGDIOBJ op = SelectObject(dc, mp);
    SetBkMode(dc, TRANSPARENT);
    MoveToEx(dc, mx, plot.top + 6, NULL);
    LineTo(dc, mx, plot.bottom - 6);
    SelectObject(dc, op);
    DeleteObject(mp);
    {
      RECT tag = {mx - 32, plot.top + 8, mx + 32, plot.top + 24};
      fillRoundRect(dc, tag, 6, RGB(236, 253, 245), RGB(16, 185, 129), 1);
      drawLabel(dc, fSmall, tag, "median x", RGB(5, 150, 105),
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
  }

  /* Empty State */
  if (pointCount == 0) {
    int cx = (plot.left + plot.right) / 2;
    int cy = (plot.top + plot.bottom) / 2;
    drawDot(dc, cx, cy - 36, 18, RGB(239, 246, 255), RGB(191, 219, 254), 1);
    drawDot(dc, cx - 5, cy - 39, 3, CLR_ACCENT_BLUE, CLR_ACCENT_BLUE, 0);
    drawDot(dc, cx + 6, cy - 33, 3, CLR_ACCENT_RED_LT, CLR_ACCENT_RED_LT, 0);

    r = (RECT){plot.left + 20, cy - 8, plot.right - 20, cy + 18};
    drawLabel(dc, fBodyBold, r, "Click anywhere to plot points",
              CLR_CANVAS_TITLE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    r = (RECT){plot.left + 20, cy + 16, plot.right - 20, cy + 38};
    drawLabel(dc, fSub, r,
              "or use \"Generate Points\" in the sidebar to create a dataset",
              CLR_CANVAS_SUB, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  /* Input Points */
  for (i = 0; i < pointCount; ++i) {
    drawDot(dc, (int)points[i].x, (int)points[i].y, 4, CLR_ACCENT_BLUE_DK,
            RGB(255, 255, 255), 1);
  }

  /* Closest Pair Highlight */
  if (closest.valid) {
    int ax = (int)closest.a.x, ay = (int)closest.a.y;
    int bx = (int)closest.b.x, by = (int)closest.b.y;
    HPEN glowPen, linePen;
    HGDIOBJ op;

    /* Outer soft halos */
    drawDot(dc, ax, ay, 14, CLR_HALO_OUTER, CLR_HALO_INNER, 1);
    drawDot(dc, bx, by, 14, CLR_HALO_OUTER, CLR_HALO_INNER, 1);

    /* Connecting line with subtle halo */
    glowPen = CreatePen(PS_SOLID, 7, CLR_HALO_INNER);
    op = SelectObject(dc, glowPen);
    MoveToEx(dc, ax, ay, NULL);
    LineTo(dc, bx, by);
    SelectObject(dc, op);
    DeleteObject(glowPen);

    linePen = CreatePen(PS_SOLID, 3, CLR_ACCENT_RED);
    op = SelectObject(dc, linePen);
    MoveToEx(dc, ax, ay, NULL);
    LineTo(dc, bx, by);
    SelectObject(dc, op);
    DeleteObject(linePen);

    /* Winning endpoints */
    drawDot(dc, ax, ay, 7, CLR_ACCENT_RED_LT, RGB(255, 255, 255), 2);
    drawDot(dc, bx, by, 7, CLR_ACCENT_RED_LT, RGB(255, 255, 255), 2);

    /* Floating Distance Pill near midpoint */
    {
      int mx = (ax + bx) / 2;
      int my = (ay + by) / 2 - 22;
      RECT pill;
      sprintf(buf, "d = %.2f px", closest.distance);
      pill.left = mx - 48;
      pill.right = mx + 48;
      pill.top = my - 11;
      pill.bottom = my + 11;
      if (pill.left < plot.left + 8) {
        OffsetRect(&pill, (plot.left + 8) - pill.left, 0);
      }
      if (pill.right > plot.right - 8) {
        OffsetRect(&pill, (plot.right - 8) - pill.right, 0);
      }
      if (pill.top < plot.top + 8) {
        OffsetRect(&pill, 0, 44);
      }
      if (pill.bottom > plot.bottom - 8) {
        OffsetRect(&pill, 0, (plot.bottom - 8) - pill.bottom);
      }
      fillRoundRect(dc, pill, 10, RGB(255, 255, 255), CLR_ACCENT_RED, 1);
      drawLabel(dc, fSmall, pill, buf, CLR_ACCENT_RED,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
  }

  RestoreDC(dc, savedDC);

  /* Crisp outer stroke on top of grid lines */
  {
    HPEN bp = CreatePen(PS_SOLID, 1, CLR_PLOT_BORDER);
    HGDIOBJ op = SelectObject(dc, bp);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, plot.left, plot.top, plot.right, plot.bottom, 12, 12);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(bp);
  }
}
#endif

#ifdef CLOSEST_PAIR_TEST
static int runCase(const char *name, const Point *input, int n,
                   double expected) {
  Pair brute = bruteForce(input, n), divide = divideConquer(input, n);
  int ok = brute.valid && divide.valid &&
           distancesMatch(brute.distance, expected) &&
           distancesMatch(brute.distance, divide.distance);
  printf("%-24s %s (brute %.12g, divide %.12g)\n", name, ok ? "PASS" : "FAIL",
         brute.distance, divide.distance);
  return ok ? 0 : 1;
}
static int runRandomConsistencyTest(void) {
  Point data[64];
  int sample, i;
  for (sample = 0; sample < 100; ++sample) {
    int n = 2 + rand() % 63;
    Pair brute, divide;
    for (i = 0; i < n; ++i) {
      data[i] = (Point){rand() % 17, rand() % 17, i, 0};
    }
    brute = bruteForce(data, n);
    divide = divideConquer(data, n);
    if (!brute.valid || !divide.valid ||
        !distancesMatch(brute.distance, divide.distance)) {
      printf("random consistency       FAIL (sample %d: %.12g vs %.12g)\n",
             sample, brute.distance, divide.distance);
      return 1;
    }
  }
  printf("random consistency       PASS (100 data sets)\n");
  return 0;
}
static int runSelfTests(void) {
  static const Point minimum[] = {{0, 0, 0, 0}, {3, 4, 1, 0}};
  static const Point duplicates[] = {
      {2, 2, 0, 0}, {7, 9, 1, 0}, {2, 2, 2, 0}, {5, 1, 3, 0}};
  static const Point collinear[] = {
      {0, 0, 0, 0}, {2, 0, 1, 0}, {5, 0, 2, 0}, {6, 0, 3, 0}};
  static const Point sameX[] = {
      {4, 1, 0, 0}, {4, 5, 1, 0}, {4, 2.25, 2, 0}, {4, 2.5, 3, 0}};
  static const Point sameY[] = {
      {1, 8, 0, 0}, {3, 8, 1, 0}, {3.4, 8, 2, 0}, {10, 8, 3, 0}};
  int failures = 0;
  failures += runCase("minimum input (2)", minimum, 2, 5.0);
  failures += runCase("duplicate points", duplicates, 4, 0.0);
  failures += runCase("collinear points", collinear, 4, 1.0);
  failures += runCase("identical X coordinates", sameX, 4, 0.25);
  failures += runCase("identical Y coordinates", sameY, 4, 0.4);
  failures += runRandomConsistencyTest();
  printf("\n%d test group(s) failed.\n", failures);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
#endif

#ifndef CLOSEST_PAIR_TEST
static LRESULT CALLBACK proc(HWND hwnd, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
  case WM_CREATE: {
    HWND btns[5];
    size_t i;
    createFonts();
    hBrInput = CreateSolidBrush(CLR_INPUT_BG);

    hEditCount = CreateWindowA("EDIT", "100",
                               WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER,
                               200, 125, 64, 18, hwnd, (HMENU)IDC_COUNT_EDIT,
                               NULL, NULL);
    SendMessageA(hEditCount, WM_SETFONT, (WPARAM)fMono, TRUE);

    hBtnGen = CreateWindowA("BUTTON", "Generate Points",
                            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 30, 154,
                            PANEL_W - 60, 32, hwnd, (HMENU)IDC_GEN_BTN, NULL,
                            NULL);
    hBtnBrute = CreateWindowA("BUTTON", "Run Brute Force",
                              WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 30, 244,
                              PANEL_W - 60, 34, hwnd, (HMENU)IDC_BRUTE_BTN,
                              NULL, NULL);
    hBtnDivide = CreateWindowA("BUTTON", "Divide & Conquer",
                               WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 30, 286,
                               PANEL_W - 60, 34, hwnd, (HMENU)IDC_DIVIDE_BTN,
                               NULL, NULL);
    hBtnCompare = CreateWindowA("BUTTON", "Compare & Verify",
                                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 30, 328,
                                PANEL_W - 60, 34, hwnd, (HMENU)IDC_COMPARE_BTN,
                                NULL, NULL);
    hBtnClear = CreateWindowA("BUTTON", "Clear Canvas",
                              WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 30, 368,
                              PANEL_W - 60, 30, hwnd, (HMENU)IDC_CLEAR_BTN,
                              NULL, NULL);

    btns[0] = hBtnGen;
    btns[1] = hBtnBrute;
    btns[2] = hBtnDivide;
    btns[3] = hBtnCompare;
    btns[4] = hBtnClear;
    for (i = 0; i < 5; ++i) {
      WNDPROC prev = (WNDPROC)SetWindowLongPtrA(
          btns[i], GWLP_WNDPROC, (LONG_PTR)btnSubclassProc);
      if (!origBtnProc)
        origBtnProc = prev;
    }
    return 0;
  }
  case WM_GETMINMAXINFO: {
    MINMAXINFO *mmi = (MINMAXINFO *)l;
    mmi->ptMinTrackSize.x = 880;
    mmi->ptMinTrackSize.y = 640;
    return 0;
  }
  case WM_ERASEBKGND:
    return 1;
  case WM_CTLCOLOREDIT: {
    HDC edc = (HDC)w;
    SetTextColor(edc, CLR_TEXT_LIGHT);
    SetBkColor(edc, CLR_INPUT_BG);
    return (LRESULT)hBrInput;
  }
  case WM_DRAWITEM: {
    LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)l;
    if (dis->CtlType == ODT_BUTTON) {
      paintButton(dis);
      return TRUE;
    }
    break;
  }
  case WM_COMMAND:
    switch (LOWORD(w)) {
    case IDC_GEN_BTN:
      generatePoints(hwnd);
      break;
    case IDC_BRUTE_BTN:
      run(hwnd, BRUTE);
      break;
    case IDC_DIVIDE_BTN:
      run(hwnd, DIVIDE);
      break;
    case IDC_COMPARE_BTN:
      compare(hwnd);
      break;
    case IDC_CLEAR_BTN:
      pointCount = 0;
      closest.valid = 0;
      selected = NONE;
      hasMedian = 0;
      bruteMs = divideMs = -1.0;
      setStatus("Canvas cleared. Ready for new points.", STATUS_INFO);
      InvalidateRect(hwnd, NULL, FALSE);
      break;
    }
    return 0;
  case WM_SETCURSOR: {
    if (LOWORD(l) == HTCLIENT) {
      POINT pt;
      RECT client, plot;
      GetCursorPos(&pt);
      ScreenToClient(hwnd, &pt);
      GetClientRect(hwnd, &client);
      plot = getPlotRect(&client);
      if (PtInRect(&plot, pt)) {
        SetCursor(LoadCursor(NULL, IDC_CROSS));
        return TRUE;
      }
      SetCursor(LoadCursor(NULL, IDC_ARROW));
      return TRUE;
    }
    break;
  }
  case WM_MOUSEMOVE: {
    int x = (int)(short)LOWORD(l), y = (int)(short)HIWORD(l);
    RECT client, plot;
    int inside;
    GetClientRect(hwnd, &client);
    plot = getPlotRect(&client);
    inside = (x >= plot.left && x <= plot.right && y >= plot.top &&
              y <= plot.bottom);
    if (inside || hoveringCanvas) {
      hoverX = x;
      hoverY = y;
      hoveringCanvas = inside;
      {
        RECT hdr = {plot.right - 200, CANVAS_PAD, plot.right + 4,
                    plot.top - 4};
        InvalidateRect(hwnd, &hdr, FALSE);
      }
    }
    if (inside) {
      TRACKMOUSEEVENT tme;
      tme.cbSize = sizeof(tme);
      tme.dwFlags = TME_LEAVE;
      tme.hwndTrack = hwnd;
      tme.dwHoverTime = 0;
      TrackMouseEvent(&tme);
    }
    return 0;
  }
  case WM_MOUSELEAVE:
    if (hoveringCanvas) {
      RECT client, plot, hdr;
      hoveringCanvas = 0;
      GetClientRect(hwnd, &client);
      plot = getPlotRect(&client);
      hdr = (RECT){plot.right - 200, CANVAS_PAD, plot.right + 4, plot.top - 4};
      InvalidateRect(hwnd, &hdr, FALSE);
    }
    return 0;
  case WM_LBUTTONDOWN: {
    int x = (int)(short)LOWORD(l), y = (int)(short)HIWORD(l);
    RECT client, plot;
    GetClientRect(hwnd, &client);
    plot = getPlotRect(&client);
    if (x >= plot.left + 4 && x <= plot.right - 4 && y >= plot.top + 4 &&
        y <= plot.bottom - 4) {
      if (pointCount < MAX_POINTS) {
        points[pointCount] = (Point){(double)x, (double)y, pointCount, 0};
        ++pointCount;
        closest.valid = 0;
        selected = NONE;
        hasMedian = 0;
        setStatus("Point plotted. Add more or run an algorithm.", STATUS_INFO);
        InvalidateRect(hwnd, NULL, FALSE);
      } else {
        setStatus("Maximum limit of 1000 points reached.", STATUS_WARN);
        InvalidateRect(hwnd, NULL, FALSE);
      }
    }
    return 0;
  }
  case WM_SIZE:
    InvalidateRect(hwnd, NULL, FALSE);
    return 0;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT client;
    int w, h;
    HDC memDC;
    HBITMAP memBmp, oldBmp;
    GetClientRect(hwnd, &client);
    w = client.right - client.left;
    h = client.bottom - client.top;
    if (w > 0 && h > 0) {
      memDC = CreateCompatibleDC(dc);
      memBmp = CreateCompatibleBitmap(dc, w, h);
      oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

      drawSidebar(memDC, &client);
      drawCanvas(memDC, &client);

      BitBlt(dc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
      SelectObject(memDC, oldBmp);
      DeleteObject(memBmp);
      DeleteDC(memDC);
    }
    EndPaint(hwnd, &ps);
    return 0;
  }
  case WM_DESTROY:
    destroyFonts();
    if (hBrInput) {
      DeleteObject(hBrInput);
      hBrInput = NULL;
    }
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcA(hwnd, m, w, l);
}

int WINAPI WinMain(HINSTANCE h, HINSTANCE p, LPSTR cmd, int show) {
  WNDCLASSA wc = {0};
  HWND hwnd;
  MSG msg;
  (void)p;
  (void)cmd;
  initTiming();
  srand((unsigned)(time(NULL) ^ GetTickCount()));
  wc.lpfnWndProc = proc;
  wc.hInstance = h;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.lpszClassName = "ClosestPairApp";
  wc.hbrBackground = NULL;
  RegisterClassA(&wc);
  hwnd = CreateWindowA(wc.lpszClassName,
                       "Closest Pair of Points  |  Divide & Conquer Studio",
                       WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE,
                       100, 60, 1180, 720, NULL, NULL, h, NULL);
  ShowWindow(hwnd, show);
  while (GetMessageA(&msg, NULL, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageA(&msg);
  }
  return 0;
}
#else
int main(void) {
  srand(12345U);
  return runSelfTests();
}
#endif
