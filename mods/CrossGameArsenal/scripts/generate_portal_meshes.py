"""
生成 DRG 低多边形（Low-Poly）硬表面风格的传送门枪与传送门 3D 网格（.obj + .mtl）。

坐标系约定（Unreal Engine 4 导入友好，单位：cm）：
- +X: 枪口前向 / 传送门法线朝外方向
- +Y: 右侧
- +Z: 上方
- 原点 (0,0,0): 传送门枪握把/手部附着中心；传送门椭圆中心

输出文件（mods/CrossGameArsenal/raw/）：
1. SM_PortalGun_LowPoly.obj (+ .mtl): 4 材质槽（Shell / Body / Core / Claws）
2. SM_PortalRing_LowPoly.obj (+ .mtl): 20 边低多边形椭圆传送门外框
3. SM_PortalSurface_Disc.obj (+ .mtl): 20 边椭圆门面片（含归一化 UV，兼容 v0.2 RenderTarget）
"""

from __future__ import annotations

import math
from pathlib import Path
from typing import List, Tuple

Vec3 = Tuple[float, float, float]
Vec2 = Tuple[float, float]


def v_sub(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_cross(a: Vec3, b: Vec3) -> Vec3:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v_norm(a: Vec3) -> Vec3:
    length = math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])
    if length < 1e-8:
        return (1.0, 0.0, 0.0)
    return (a[0] / length, a[1] / length, a[2] / length)


class ObjBuilder:
    """轻量级多材质 Low-Poly OBJ 构建器（每面输出平直法线，还原 DRG 硬表面切面感）。"""

    def __init__(self, name: str) -> None:
        self.name = name
        self.vertices: List[Vec3] = []
        self.uvs: List[Vec2] = []
        self.normals: List[Vec3] = []
        # material -> list of tuples of (v_idx, uv_idx, n_idx) (1-based)
        self.faces_by_mat: dict[str, List[List[Tuple[int, int, int]]]] = {}

    def add_vert(self, p: Vec3) -> int:
        self.vertices.append(p)
        return len(self.vertices)

    def add_uv(self, uv: Vec2) -> int:
        self.uvs.append(uv)
        return len(self.uvs)

    def add_normal(self, n: Vec3) -> int:
        self.normals.append(n)
        return len(self.normals)

    def add_tri(self, mat: str, p0: Vec3, p1: Vec3, p2: Vec3,
                uv0: Vec2 = (0.0, 0.0), uv1: Vec2 = (1.0, 0.0), uv2: Vec2 = (0.5, 1.0)) -> None:
        n = v_norm(v_cross(v_sub(p1, p0), v_sub(p2, p0)))
        ni = self.add_normal(n)
        v0, v1, v2 = self.add_vert(p0), self.add_vert(p1), self.add_vert(p2)
        t0, t1, t2 = self.add_uv(uv0), self.add_uv(uv1), self.add_uv(uv2)
        self.faces_by_mat.setdefault(mat, []).append([(v0, t0, ni), (v1, t1, ni), (v2, t2, ni)])

    def add_quad(self, mat: str, p0: Vec3, p1: Vec3, p2: Vec3, p3: Vec3,
                 uv0: Vec2 = (0.0, 0.0), uv1: Vec2 = (1.0, 0.0),
                 uv2: Vec2 = (1.0, 1.0), uv3: Vec2 = (0.0, 1.0)) -> None:
        self.add_tri(mat, p0, p1, p2, uv0, uv1, uv2)
        self.add_tri(mat, p0, p2, p3, uv0, uv2, uv3)

    def add_loft(
        self,
        mat: str,
        rings: List[List[Vec3]],
        cap_start: bool = True,
        cap_end: bool = True,
    ) -> None:
        """沿 X 轴（或任意中心轴）连接多组等顶点数横截面环。"""
        n_rings = len(rings)
        seg = len(rings[0])
        for r in range(n_rings - 1):
            ring_a = rings[r]
            ring_b = rings[r + 1]
            u_a = r / max(1, n_rings - 1)
            u_b = (r + 1) / max(1, n_rings - 1)
            for i in range(seg):
                j = (i + 1) % seg
                v_i = i / seg
                v_j = (i + 1) / seg
                self.add_quad(
                    mat,
                    ring_a[i], ring_b[i], ring_b[j], ring_a[j],
                    (u_a, v_i), (u_b, v_i), (u_b, v_j), (u_a, v_j),
                )
        if cap_start:
            ring0 = rings[0]
            cx = sum(p[0] for p in ring0) / seg
            cy = sum(p[1] for p in ring0) / seg
            cz = sum(p[2] for p in ring0) / seg
            center = (cx, cy, cz)
            for i in range(seg):
                j = (i + 1) % seg
                self.add_tri(mat, center, ring0[j], ring0[i])
        if cap_end:
            ring1 = rings[-1]
            cx = sum(p[0] for p in ring1) / seg
            cy = sum(p[1] for p in ring1) / seg
            cz = sum(p[2] for p in ring1) / seg
            center = (cx, cy, cz)
            for i in range(seg):
                j = (i + 1) % seg
                self.add_tri(mat, center, ring1[i], ring1[j])

    def add_box(self, mat: str, x0: float, x1: float, y0: float, y1: float, z0: float, z1: float) -> None:
        p000 = (x0, y0, z0)
        p100 = (x1, y0, z0)
        p110 = (x1, y1, z0)
        p010 = (x0, y1, z0)
        p001 = (x0, y0, z1)
        p101 = (x1, y0, z1)
        p111 = (x1, y1, z1)
        p011 = (x0, y1, z1)
        # +X, -X, +Y, -Y, +Z, -Z
        self.add_quad(mat, p100, p110, p111, p101)
        self.add_quad(mat, p010, p000, p001, p011)
        self.add_quad(mat, p010, p011, p111, p110)
        self.add_quad(mat, p000, p100, p101, p001)
        self.add_quad(mat, p001, p101, p111, p011)
        self.add_quad(mat, p000, p010, p110, p100)

    def add_tube_segment(self, mat: str, p_start: Vec3, p_end: Vec3, r_start: float, r_end: float, seg: int = 6) -> None:
        """两点间构建低多边形斜柱（用于三爪机械臂）。"""
        axis = v_norm(v_sub(p_end, p_start))
        ref = (0.0, 0.0, 1.0) if abs(axis[2]) < 0.9 else (0.0, 1.0, 0.0)
        u = v_norm(v_cross(axis, ref))
        v = v_norm(v_cross(axis, u))

        def make_ring(center: Vec3, radius: float) -> List[Vec3]:
            pts = []
            for i in range(seg):
                ang = 2.0 * math.pi * i / seg
                ca, sa = math.cos(ang), math.sin(ang)
                pts.append((
                    center[0] + (u[0] * ca + v[0] * sa) * radius,
                    center[1] + (u[1] * ca + v[1] * sa) * radius,
                    center[2] + (u[2] * ca + v[2] * sa) * radius,
                ))
            return pts

        self.add_loft(mat, [make_ring(p_start, r_start), make_ring(p_end, r_end)], cap_start=True, cap_end=True)

    def save(self, obj_path: Path, mtl_path: Path, materials: dict[str, dict]) -> Tuple[int, int]:
        mtl_lines = [f"# Material library for {self.name}"]
        for mat_name, props in materials.items():
            kd = props["kd"]
            ke = props.get("ke", (0.0, 0.0, 0.0))
            mtl_lines.append(f"\nnewmtl {mat_name}")
            mtl_lines.append(f"Kd {kd[0]:.4f} {kd[1]:.4f} {kd[2]:.4f}")
            mtl_lines.append(f"Ke {ke[0]:.4f} {ke[1]:.4f} {ke[2]:.4f}")
            mtl_lines.append("Ks 0.2500 0.2500 0.2500")
            mtl_lines.append("Ns 40.0000")
            mtl_lines.append("d 1.0000")
        mtl_path.write_text("\n".join(mtl_lines) + "\n", encoding="utf-8")

        lines = [
            f"# Generated by generate_portal_meshes.py for AwesomeDRG",
            f"mtllib {mtl_path.name}",
            f"o {self.name}",
        ]
        for vx, vy, vz in self.vertices:
            lines.append(f"v {vx:.4f} {vy:.4f} {vz:.4f}")
        for ux, uy in self.uvs:
            lines.append(f"vt {ux:.4f} {uy:.4f}")
        for nx, ny, nz in self.normals:
            lines.append(f"vn {nx:.4f} {ny:.4f} {nz:.4f}")

        tri_count = 0
        for mat_name, faces in self.faces_by_mat.items():
            lines.append(f"g {self.name}_{mat_name}")
            lines.append(f"usemtl {mat_name}")
            for face in faces:
                tok = " ".join(f"{vi}/{ti}/{ni}" for vi, ti, ni in face)
                lines.append(f"f {tok}")
                tri_count += 1

        obj_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        return len(self.vertices), tri_count


def ring_x(x: float, ry: float, rz: float, seg: int = 10, cy: float = 0.0, cz: float = 0.0, phase: float = 0.0) -> List[Vec3]:
    pts = []
    for i in range(seg):
        ang = 2.0 * math.pi * i / seg + phase
        pts.append((x, cy + math.cos(ang) * ry, cz + math.sin(ang) * rz))
    return pts


def build_portal_gun(out_dir: Path) -> Tuple[int, int]:
    """构建 DRG Low-Poly 风格阿波罗/光圈科技传送门枪（总长约 56 cm，4 材质槽）。"""
    b = ObjBuilder("SM_PortalGun_LowPoly")
    seg = 10
    phase = math.pi / seg

    # 1. 深色内芯枪体与握把框架（M_PortalGun_Body）
    body_profile = [
        (-16.0, 4.2, 4.8, 0.0),
        (-10.0, 5.2, 5.8, 0.5),
        (2.0, 5.0, 5.6, 0.8),
        (14.0, 4.4, 4.6, 0.8),
        (28.0, 4.0, 4.0, 0.8),
        (35.0, 4.6, 4.6, 0.8),
        (38.0, 3.6, 3.6, 0.8),
    ]
    b.add_loft(
        "M_PortalGun_Body",
        [ring_x(x, ry, rz, seg=seg, cz=cz, phase=phase) for x, ry, rz, cz in body_profile],
    )
    # 底部矮人粗犷握把 + 护手导轨
    b.add_box("M_PortalGun_Body", -12.0, -4.0, -2.2, 2.2, -13.0, -3.5)
    b.add_box("M_PortalGun_Body", -4.0, 14.0, -1.8, 1.8, -6.2, -3.5)
    # 后端护臂箍环
    b.add_loft(
        "M_PortalGun_Body",
        [
            ring_x(-18.5, 5.5, 6.2, seg=seg, cz=0.0, phase=phase),
            ring_x(-15.0, 5.8, 6.5, seg=seg, cz=0.2, phase=phase),
        ],
    )

    # 2. 标志性光圈科技白色流线切面外壳（M_PortalGun_Shell）
    # 后部圆润蛋形白壳（偏上方覆盖枪身，保留下方深色结构）
    rear_shell = [
        (-14.5, 5.6, 6.0, 1.4),
        (-9.0, 7.8, 8.2, 2.2),
        (-1.0, 8.2, 8.5, 2.4),
        (7.5, 7.2, 7.4, 2.0),
        (11.5, 5.5, 5.6, 1.4),
    ]
    b.add_loft(
        "M_PortalGun_Shell",
        [ring_x(x, ry, rz, seg=seg, cz=cz, phase=phase) for x, ry, rz, cz in rear_shell],
    )
    # 前段标志性喇叭形白色护罩（中间留出能量发光管窗口）
    front_shroud = [
        (22.5, 5.0, 5.0, 0.8),
        (26.0, 6.8, 6.8, 0.8),
        (33.0, 7.4, 7.4, 0.8),
        (36.8, 6.2, 6.2, 0.8),
    ]
    b.add_loft(
        "M_PortalGun_Shell",
        [ring_x(x, ry, rz, seg=seg, cz=cz, phase=phase) for x, ry, rz, cz in front_shroud],
    )

    # 3. 发光能量核心管 & 枪口内环（M_PortalGun_Core — 运行时蓝/橙动态变色！）
    core_tube = [
        (10.5, 3.0, 3.0, 4.6),
        (12.5, 3.6, 3.6, 4.8),
        (21.5, 3.6, 3.6, 4.8),
        (23.5, 2.8, 2.8, 4.6),
    ]
    b.add_loft(
        "M_PortalGun_Core",
        [ring_x(x, ry, rz, seg=8, cz=cz) for x, ry, rz, cz in core_tube],
    )
    # 枪口发光发射晶核
    muzzle_core = [
        (37.2, 2.8, 2.8, 0.8),
        (40.2, 2.2, 2.2, 0.8),
        (41.5, 1.1, 1.1, 0.8),
    ]
    b.add_loft(
        "M_PortalGun_Core",
        [ring_x(x, ry, rz, seg=8, cz=cz) for x, ry, rz, cz in muzzle_core],
    )

    # 4. 标志性前方 3 根 120° 展开再收拢的金属发射机械爪（M_PortalGun_Claws）
    for k in range(3):
        ang = math.radians(90.0 + k * 120.0)
        cy = math.cos(ang)
        cz = math.sin(ang)
        p_base = (33.5, cy * 6.5, 0.8 + cz * 6.5)
        p_elbow = (41.0, cy * 9.2, 0.8 + cz * 9.2)
        p_tip = (47.5, cy * 4.4, 0.8 + cz * 4.4)
        b.add_tube_segment("M_PortalGun_Claws", p_base, p_elbow, 1.15, 0.95, seg=6)
        b.add_tube_segment("M_PortalGun_Claws", p_elbow, p_tip, 0.90, 0.45, seg=6)

    # 顶部小桥架连杆（连接前后白壳，框住中间蓝/橙核心管）
    b.add_box("M_PortalGun_Claws", 9.0, 24.5, -1.2, 1.2, 8.0, 9.6)

    mats = {
        "M_PortalGun_Shell": {"kd": (0.90, 0.91, 0.94)},
        "M_PortalGun_Body": {"kd": (0.14, 0.16, 0.19)},
        "M_PortalGun_Core": {"kd": (0.05, 0.55, 1.00), "ke": (0.10, 0.65, 1.00)},
        "M_PortalGun_Claws": {"kd": (0.24, 0.27, 0.31)},
    }
    return b.save(out_dir / "SM_PortalGun_LowPoly.obj", out_dir / "SM_PortalGun_LowPoly.mtl", mats)


def build_portal_ring(out_dir: Path) -> Tuple[int, int]:
    """构建 20 边 DRG 低模椭圆传送门光环外框（宽 190cm × 高 275cm，法线朝 +X）。"""
    b = ObjBuilder("SM_PortalRing_LowPoly")
    seg = 20
    ry_in, rz_in = 84.0, 124.0
    ry_mid, rz_mid = 96.0, 138.0
    ry_out, rz_out = 104.0, 146.0

    # 4 圈横截面构成有厚度的多面体倒角环
    profile = [
        (0.0, ry_out, rz_out),
        (6.0, ry_mid, rz_mid),
        (7.5, ry_in, rz_in),
        (0.0, ry_in, rz_in),
    ]
    n_prof = len(profile)
    for i in range(seg):
        j = (i + 1) % seg
        a0 = 2.0 * math.pi * i / seg
        a1 = 2.0 * math.pi * j / seg
        c0, s0 = math.cos(a0), math.sin(a0)
        c1, s1 = math.cos(a1), math.sin(a1)
        for p in range(n_prof):
            q = (p + 1) % n_prof
            xp, ryp, rzp = profile[p]
            xq, ryq, rzq = profile[q]
            b.add_quad(
                "M_Portal_Blue",
                (xp, c0 * ryp, s0 * rzp),
                (xq, c0 * ryq, s0 * rzq),
                (xq, c1 * ryq, s1 * rzq),
                (xp, c1 * ryp, s1 * rzp),
                (i / seg, p / n_prof),
                (i / seg, (p + 1) / n_prof),
                ((i + 1) / seg, (p + 1) / n_prof),
                ((i + 1) / seg, p / n_prof),
            )

    mats = {
        "M_Portal_Blue": {"kd": (0.05, 0.55, 1.00), "ke": (0.15, 0.75, 1.00)},
    }
    return b.save(out_dir / "SM_PortalRing_LowPoly.obj", out_dir / "SM_PortalRing_LowPoly.mtl", mats)


def build_portal_disc(out_dir: Path) -> Tuple[int, int]:
    """构建 20 边椭圆传送门内部表面片（法线朝 +X，归一化 [0,1] UV，兼容 v0.2 RenderTarget）。"""
    b = ObjBuilder("SM_PortalSurface_Disc")
    seg = 20
    ry, rz = 86.0, 126.0
    x_plane = 3.0
    center = (x_plane, 0.0, 0.0)
    for i in range(seg):
        j = (i + 1) % seg
        a0 = 2.0 * math.pi * i / seg
        a1 = 2.0 * math.pi * j / seg
        c0, s0 = math.cos(a0), math.sin(a0)
        c1, s1 = math.cos(a1), math.sin(a1)
        p1 = (x_plane, c0 * ry, s0 * rz)
        p2 = (x_plane, c1 * ry, s1 * rz)
        uv0 = (0.5, 0.5)
        uv1 = (0.5 + 0.5 * c0, 0.5 + 0.5 * s0)
        uv2 = (0.5 + 0.5 * c1, 0.5 + 0.5 * s1)
        b.add_tri("M_Portal_Surface", center, p1, p2, uv0, uv1, uv2)

    mats = {
        "M_Portal_Surface": {"kd": (0.04, 0.35, 0.85), "ke": (0.08, 0.50, 1.00)},
    }
    return b.save(out_dir / "SM_PortalSurface_Disc.obj", out_dir / "SM_PortalSurface_Disc.mtl", mats)


def main() -> None:
    out_dir = Path(__file__).resolve().parent.parent / "raw"
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, fn in [
        ("SM_PortalGun_LowPoly", build_portal_gun),
        ("SM_PortalRing_LowPoly", build_portal_ring),
        ("SM_PortalSurface_Disc", build_portal_disc),
    ]:
        verts, tris = fn(out_dir)
        print(f"[OK] Generated {name}.obj ({verts} verts, {tris} tris) -> {out_dir}")


if __name__ == "__main__":
    main()
