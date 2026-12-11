"""실험 1 그래프: 조건별 kernel_us / user_us 상자 그림 두 장 + 조건별 표        담당: A
사용 (노트북): python scripts/plot_latency.py c1.csv c2.csv c3.csv c4.csv
필요: pip install matplotlib
- user_us는 드물게 ms 단위로 튀는 값이 있어 세로축을 로그 눈금으로 그린다.
- 빨간 점선 = 엔코더 폴링 주기 0.5ms.
"""
import csv
import sys

import matplotlib.pyplot as plt

LABELS = {"c1": "① 게임만", "c2": "② +화면", "c3": "③ 전 코어 부하\n(격리 없음)", "c4": "④ 응용 코어 부하"}
plt.rcParams["font.family"] = ["Malgun Gothic", "AppleGothic", "NanumGothic", "Noto Sans CJK JP", "DejaVu Sans"]
plt.rcParams["axes.unicode_minus"] = False


def load(path):
    k, u, tick = [], [], ""
    with open(path, encoding="utf-8") as f:
        for row in csv.reader(f):
            if not row or row[0] == "i":
                continue
            if row[0].startswith("#"):
                tick = ",".join(row)
                continue
            k.append(float(row[1]))
            u.append(float(row[2]))
    return k, u, tick


def pct(v, p):
    s = sorted(v)
    return s[min(len(s) - 1, int(len(s) * p / 100))]


files = sys.argv[1:] or ["c1.csv", "c2.csv", "c3.csv", "c4.csv"]
names, ks, us = [], [], []
print(f"{'조건':<6}{'n':>6}{'kernel 중앙':>12}{'kernel 99%':>12}{'kernel 최대':>12}{'user 중앙':>12}{'user 99%':>12}{'user 최대':>12}")
for p in files:
    k, u, tick = load(p)
    key = p.rsplit("/", 1)[-1].split(".")[0]
    names.append(LABELS.get(key, key))
    ks.append(k)
    us.append(u)
    print(f"{key:<6}{len(k):>6}{pct(k,50):>12.1f}{pct(k,99):>12.1f}{max(k):>12.1f}"
          f"{pct(u,50):>12.1f}{pct(u,99):>12.1f}{max(u):>12.1f}   {tick}")

for data, title, out, log in ((ks, "커널이 알아챈 지연 (kernel_us = t1 − t0)", "exp1_kernel.png", False),
                              (us, "응용이 알아챈 지연 (user_us = 깨어난 시각 − t0)", "exp1_user.png", True)):
    fig, ax = plt.subplots(figsize=(10, 5.6))
    ax.boxplot(data, whis=(1, 99),
               flierprops=dict(marker="o", markersize=4, markerfacecolor="none", markeredgecolor="#555"))
    ax.set_xticks(range(1, len(names) + 1), names)   # matplotlib 버전과 상관없이
    if log:
        ax.set_yscale("log")
        ax.set_ylim(30, 8000)
        ticks = [50, 100, 200, 500, 1000, 2000, 5000]
        ax.set_yticks(ticks, [f"{t:,}" for t in ticks])
        ax.set_ylabel("지연 (µs, 로그 눈금)")
        bottom = 36
    else:
        ax.set_ylim(-45, 560)
        ax.set_ylabel("지연 (µs)")
        bottom = -30
    ax.axhline(500, color="#d62728", ls="--", lw=1.2)
    ax.text(0.55, 505, "0.5ms (폴링 주기)", color="#d62728", fontsize=9, va="bottom")
    for i, d in enumerate(data, 1):
        ax.annotate(f"최대 {max(d):,.0f}", (i, max(d)), xytext=(22, 0), textcoords="offset points",
                    fontsize=9, va="center")
        ax.text(i, bottom, f"중앙값 {pct(d, 50):.0f}", ha="center", fontsize=9, color="#333")
    ax.set_title(title)
    ax.grid(axis="y", alpha=0.3, which="both")
    ax.text(0.99, 0.98, "상자: 25~75%, 수염: 1~99%, 점: 그 밖의 값", transform=ax.transAxes,
            fontsize=8.5, va="top", ha="right", color="#555")
    fig.tight_layout()
    fig.savefig(out, dpi=150)
    print("저장:", out)
