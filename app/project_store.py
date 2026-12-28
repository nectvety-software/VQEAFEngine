"""VXPEngine project registry — UI compatible với Home/Grid cũ, project sinh theo template MRE VXP + core coremre."""
from __future__ import annotations
import json, os, re, time, unicodedata
from dataclasses import asdict, dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import Iterable
from PySide6.QtCore import QStandardPaths

import qeapp_sdk
from signing_service import (
    DEV_CERT_ID,
    ensure_app_id,
    generate_app_id,
    purge_signing_artifacts,
    read_app_id,
    validate_app_id,
)

ENGINE_VERSION = "2.0.0"
COREMRE_VERSION = ENGINE_VERSION

PROJECT_TEMPLATES = {
    "qeapp": {"name": "QEAPP script cũ (.qe → .qeapp)", "description": "Kịch bản khai báo format_version 1 (.qe): build ra <tên>.qeapp cho công cụ cũ, KHÔNG phải gói .vqg format 2 mà nova-package của QEAF OS cài đặt. Nên dùng QEAPP native (C hoặc Rust)."},
    "qeapp-native": {"name": "QEAPP native (C/.qen → .vqg)", "description": "Cấu trúc như template_qeapp_native: native ABI v6, src/main.c, build sinh native/arm64/app.qen và gói .vqg cài được trên QEAF OS (arm64). Build .vqg arm64; Run tự build x86_64 cho qeaf-sim."},
    "qeapp-rust": {"name": "QEAPP native (Rust/.qen → .vqg)", "description": "Cấu trúc như template_qeapp_rust: native ABI v6, src/main.rs, sdk/rust/ vendored, build sinh native/arm64/app.qen bằng rustc và đóng gói .vqg cho QEAF OS. Build .vqg arm64; Run tự build x86_64 cho qeaf-sim."},
}
INVALID_WINDOWS_NAMES = {"CON","PRN","AUX","NUL",*(f"COM{i}" for i in range(1,10)),*(f"LPT{i}" for i in range(1,10))}

@dataclass(slots=True)
class ProjectInfo:
    name: str
    path: str
    created_at: str
    modified_at: str
    engine_version: str = ENGINE_VERSION
    platform: str = "QEAF (720x1560)"
    preview_variant: int = 0
    framework: str = "QEAF"
    framework_version: str = ""
    language: str = "C (QEAF SDK)"
    app_name: str = ""
    developer: str = "QEAF"
    ram_kb: str = "800"
    api_list: str = "Display Input Storage"
    imsi: str = "91234567890"
    app_id: str = "0"
    template_key: str = "qeapp-native"
    native_enabled: bool = False
    viewport_width: int = 240
    viewport_height: int = 320
    aspect_ratio: str = "3:4"
    package_name: str = "org.vqeaf.test"
    layout_version: int = 1
    template_version: str = ""
    kind: str = "vxp"

    @property
    def folder(self): return Path(self.path)
    @property
    def descriptor(self): return self.folder / "project.qeapp.json"
    @property
    def package_path(self): return Path(*self.package_name.split("."))
    @property
    def cert_id(self):
        """Certid luôn do engine cấp khi build; project không giữ chứng thư."""
        return DEV_CERT_ID

    @property
    def is_signed_ready(self) -> bool:
        """True khi project đã có App ID riêng do engine cấp."""
        return self.app_id != "0"

class ProjectStore:
    def __init__(self):
        app_data = QStandardPaths.writableLocation(QStandardPaths.AppDataLocation)
        if not app_data: app_data = str(Path.home()/".vxpe_storage")
        self.data_dir = Path(app_data)/"VXPEngine"
        self.data_dir.mkdir(parents=True, exist_ok=True)
        self.registry_path = self.data_dir/"projects.json"
    @staticmethod
    def default_projects_directory(): 
        docs=QStandardPaths.writableLocation(QStandardPaths.DocumentsLocation)
        base=Path(docs) if docs else Path.home()/"Documents"
        return base/"VXP Projects"
    @staticmethod
    def validate_project_name(name): 
        v=name.strip()
        if not v: raise ValueError("Nhập tên dự án.")
        if len(v)>60: raise ValueError("Tên quá dài.")
        if re.search(r'[<>:"/\\|?*\x00-\x1F]',v): raise ValueError('Ký tự cấm')
        if v.rstrip(". ")!=v: raise ValueError("Không kết thúc bằng .")
        if v.split(".",1)[0].upper() in INVALID_WINDOWS_NAMES: raise ValueError("Tên Windows reserved.")
        return v
    @staticmethod
    def app_name_from_project(name):
        a=unicodedata.normalize("NFKD",name)
        a="".join(c for c in a if not unicodedata.combining(c))
        s=re.sub(r"[^a-z0-9]+","_",a.lower()).strip("_")
        s=re.sub(r"_+","_",s)
        if not s: s="my_vxp"
        if s[0].isdigit(): s=f"vxp_{s}"
        return s[:24].rstrip("_") or "my_vxp"
    @staticmethod
    def package_from_project_name(name):
        a=unicodedata.normalize("NFKD",name)
        a="".join(c for c in a if not unicodedata.combining(c))
        s=re.sub(r"[^a-z0-9]+","_",a.lower()).strip("_")
        s=re.sub(r"_+","_",s)
        if not s: s="ten_project"
        if s[0].isdigit(): s=f"game_{s}"
        return f"org.vqeaf.{s[:40].rstrip('_')}"
    @staticmethod
    def validate_app_name(v):
        v=v.strip()
        if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]{1,30}",v): raise ValueError("APP_NAME")
        return v
    @staticmethod
    def validate_package_name(v):
        v=v.strip().lower()
        if not re.fullmatch(r"[a-z][a-z0-9_]*(?:\.[a-z][a-z0-9_]*){1,}",v): raise ValueError("Package ID")
        return v
    def load(self):
        if not self.registry_path.exists(): return []
        try: raw=json.loads(self.registry_path.read_text(encoding="utf-8"))
        except: return []
        projects=[]; seen=set(); valid=set(ProjectInfo.__dataclass_fields__)
        for item in raw if isinstance(raw,list) else []:
            if not isinstance(item,dict): continue
            norm={k:v for k,v in item.items() if k in valid}
            # compat: legacy projects may only have package_name; map it to app_name
            if "app_name" not in norm and "package_name" in item:
                try:
                    pkg=str(item["package_name"])
                    last=pkg.split(".")[-1]
                    norm["app_name"]=self.app_name_from_project(last)
                except: pass
            # compat: legacy registry lưu "appid"; "certid" không còn thuộc project
            if "app_id" not in norm and "appid" in item:
                try: norm["app_id"]=validate_app_id(item["appid"])
                except: pass
            try: p=ProjectInfo(**norm)
            except: continue
            import os; n=os.path.normcase(os.path.abspath(p.path))
            if n in seen or not Path(p.path).exists(): continue
            seen.add(n); projects.append(p)
        changed=False
        for p in projects:
            # Không bao giờ để chứng thư/khóa ký nằm trong project của người dùng.
            self.purge_signing(p)
            # Project cũ chưa có App ID riêng → engine cấp lúc nạp, không trùng id đang tồn tại
            if p.app_id=="0":
                p.app_id=generate_app_id(self.reserved_app_ids(excluding=p.path))
                try: self._write_descriptor(p)
                except: pass
                changed=True
        if changed: self.save(projects)
        projects.sort(key=lambda p: p.modified_at, reverse=True)
        return projects
    def reserved_app_ids(self, excluding=None):
        excluded=os.path.normcase(os.path.abspath(excluding)) if excluding else None
        ids=set()
        try: raw=json.loads(self.registry_path.read_text(encoding="utf-8"))
        except: return ids
        for item in raw if isinstance(raw,list) else []:
            if not isinstance(item,dict): continue
            path=item.get("path")
            if excluded is not None and path and os.path.normcase(os.path.abspath(str(path)))==excluded: continue
            value=item.get("app_id", item.get("appid","0"))
            try: value=validate_app_id(value)
            except: continue
            if value!="0": ids.add(value)
        return ids
    def purge_signing(self, project_or_path):
        """Xóa khóa ký/thư mục signing lọt vào project (chỉ tài sản do engine sở hữu)."""
        path = getattr(project_or_path, "path", project_or_path)
        try: return purge_signing_artifacts(path)
        except OSError: return []
    def sync_app_id(self, project):
        """Bảo đảm project có App ID riêng trong descriptor, không trùng project khác."""
        project.app_id=ensure_app_id(project.path, self.reserved_app_ids(excluding=project.path))
        return project.app_id
    def save(self, projects):
        payload=[asdict(p) for p in projects]
        content=json.dumps(payload, ensure_ascii=False, indent=2)
        tmp=self.registry_path.with_suffix(".tmp")
        tmp.write_text(content, encoding="utf-8")
        last_error=None
        for attempt in range(4):
            try:
                tmp.replace(self.registry_path)
                return
            except OSError as error:
                # Windows: antivirus/process khác có thể khóa registry tạm — thử lại rồi ghi trực tiếp.
                last_error=error
                time.sleep(0.05 * (attempt + 1))
        try:
            self.registry_path.write_text(content, encoding="utf-8")
        except OSError:
            raise last_error from None
        try:
            tmp.unlink()
        except OSError:
            pass
    def upsert(self, project):
        if project.app_id=="0":
            # Project được mở lại từ máy/thư mục khác: ưu tiên App ID đã lưu trong descriptor.
            try: project.app_id=read_app_id(project.path)
            except OSError: pass
        if project.app_id=="0":
            project.app_id=generate_app_id(self.reserved_app_ids(excluding=project.path))
        projects=self.load()
        n=os.path.normcase(os.path.abspath(project.path))
        projects=[p for p in projects if os.path.normcase(os.path.abspath(p.path))!=n]
        projects.insert(0,project); self.save(projects); return project
    def remove(self, path):
        import os; n=os.path.normcase(os.path.abspath(path))
        self.save([p for p in self.load() if os.path.normcase(os.path.abspath(p.path))!=n])
    def touch(self, project):
        project.modified_at=datetime.now(timezone.utc).isoformat()
        return self.upsert(project)
    def create_project(self, name, base_directory, app_name=None, developer="VXPstore", ram_kb="800", api_list="File Audio ProMng", template_key="qeapp-native", **kwargs):
        # Legacy compat: package_name -> app_name, viewport -> 240x320, native_enabled ignored
        if app_name is None and "package_name" in kwargs:
            pkg=str(kwargs["package_name"]).strip()
            last=pkg.split(".")[-1] if "." in pkg else pkg
            try: app_name=self.validate_app_name(last)
            except: app_name=self.app_name_from_project(name)
        project_name=self.validate_project_name(name)
        app=self.validate_app_name(app_name or self.app_name_from_project(project_name))
        if not base_directory.strip(): raise ValueError("Chọn thư mục lưu.")
        base=Path(base_directory).expanduser(); base.mkdir(parents=True, exist_ok=True)
        project_dir=base/project_name
        if project_dir.exists() and any(project_dir.iterdir()): raise FileExistsError(f"Thư mục '{project_dir}' đã tồn tại.")
        tk=template_key if template_key in PROJECT_TEMPLATES else "qeapp-native"
        project_dir.mkdir(parents=True, exist_ok=True)
        now=datetime.now(timezone.utc).isoformat()
        if tk in {"qeapp", "qeapp-native", "qeapp-rust"}:
            return self._create_qeapp_project(project_name, project_dir, tk, now, kwargs)
        raise ValueError(f"Loại dự án không hỗ trợ: {tk}")
    def _create_qeapp_project(self, project_name, project_dir, template_key, now, kwargs):
        """Scaffold dự án QEAPP đúng cấu trúc examples/*-qeapp (SDK VQEAF)."""
        import shutil
        slug=qeapp_sdk.slugify(project_name)
        pkg_name=str(kwargs.get("package_name") or f"org.vqeaf.{slug.replace('-', '_')}").strip().lower()
        try: pkg_name=self.validate_package_name(pkg_name)
        except ValueError: pkg_name=f"org.vqeaf.{slug.replace('-', '_')}"
        # manifest.id chỉ cho phép [a-z0-9.-]; package ID của IDE cho phép cả '_'
        manifest_id=re.sub(r"[^a-z0-9.-]+","-",pkg_name).strip("-.")
        if not re.fullmatch(r"[a-z0-9]+(?:[.-][a-z0-9]+)+",manifest_id):
            manifest_id=f"org.vqeaf.{slug}"
        native=template_key=="qeapp-native"
        rust=template_key=="qeapp-rust"
        template_dir=Path(__file__).resolve().parent.parent/(
            "template_qeapp_rust" if rust else
            "template_qeapp_native" if native else "template_qeapp")
        if not template_dir.is_dir(): raise FileNotFoundError(f"Thiếu thư mục template {template_dir.name}/ trong VQEAFEngine.")
        # "native" and "build" hold build artifacts, not template content. They
        # are skipped so that building the template in place (which `qeaf build`
        # writes to native/<arch>/app.qen) cannot leak a stale module into a
        # project the user creates afterwards -- the copied .qen would shadow
        # the real build result and ship old code under a new manifest.
        shutil.copytree(template_dir,project_dir,dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("build","__pycache__","native"))
        manifest=json.loads((project_dir/"manifest.json").read_text(encoding="utf-8"))
        manifest.update({"id":manifest_id,"name":project_name})
        (project_dir/"manifest.json").write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
        packaging={"format":"qeapp-packaging","format_version":1,"name":slug}
        if rust: packaging["language"]="rust"
        (project_dir/"packaging"/"package.json").write_text(json.dumps(packaging,indent=2)+"\n",encoding="utf-8")
        if rust:
            # A Rust project has no src/main.qe to overwrite, and the C design
            # generator must never run into it: qecompile rejects a project that
            # has both .c and .rs under src/, so any stray ui_design.c would make
            # the project unbuildable. Dropping design/ui.json is what keeps the
            # designer from generating one.
            design=project_dir/"design"/"ui.json"
            if design.is_file(): design.unlink()
            if design.parent.is_dir() and not any(design.parent.iterdir()):
                design.parent.rmdir()
        elif not native:
            identifier=re.sub(r"[^A-Za-z0-9_]","",project_name) or "App"
            if identifier[0].isdigit(): identifier="App"+identifier
            script=f"app {identifier}\nprint {json.dumps('Hello from '+project_name,ensure_ascii=False)}\n"
            (project_dir/manifest["entry"]).write_text(script,encoding="utf-8")
        for folder in ("releases","debug"):
            (project_dir/"build"/folder).mkdir(parents=True,exist_ok=True)
        project=ProjectInfo(name=project_name,path=str(project_dir.resolve()),created_at=now,modified_at=now,
                            preview_variant=abs(hash(str(project_dir)))%6,
                            app_name=self.app_name_from_project(project_name),
                            template_key=template_key,kind="qeapp",
                            platform=("QEAPP (native ABI v6, Rust)" if rust else
                                      "QEAPP (native ABI v6)" if native else "QEAPP (.qe)"),
                            framework="VQEAF SDK",
                            language=("Rust (native .qen)" if rust else
                                      "C (native .qen)" if native else "QE (.qe)"),
                            package_name=pkg_name)
        self._write_descriptor(project)
        return self.upsert(project)
    def register_existing(self, path):
        p=Path(path).expanduser().resolve()
        if not p.is_dir(): raise ValueError("Không phải thư mục.")
        manifest=qeapp_sdk.read_manifest(p)
        if manifest is not None:
            now=datetime.now(timezone.utc).isoformat()
            native=str(manifest.get("entry","")).endswith(".qen")
            # A native project can be C or Rust, and the entry path looks the
            # same either way. Rust is detected by the source it actually has,
            # so a scaffold copied in from the SDK is registered correctly
            # instead of being labelled C and then failing to build.
            rust=native and any((p/"src").rglob("*.rs"))
            template_key="qeapp-rust" if rust else "qeapp-native" if native else "qeapp"
            info=ProjectInfo(name=str(manifest.get("name") or p.name),path=str(p),created_at=now,modified_at=now,
                             app_name=self.app_name_from_project(str(manifest.get("name") or p.name)),
                             template_key=template_key,kind="qeapp",
                             platform=("QEAPP (native ABI v6, Rust)" if rust else
                                       "QEAPP (native ABI v6)" if native else "QEAPP (.qe)"),
                             framework="VQEAF SDK",
                             language=("Rust (native .qen)" if rust else
                                       "C (native .qen)" if native else "QE (.qe)"),
                             package_name=str(manifest.get("id") or p.name))
            info=self.upsert(info)
            self._write_descriptor(info)
            return info
        desc=p/"project.qeapp.json"
        if desc.exists():
            data={}
            try: data=json.loads(desc.read_text(encoding="utf-8"))
            except (OSError, ValueError): data={}
            if not isinstance(data, dict): data={}
            name=data.get("name") or p.name
            now=datetime.now(timezone.utc).isoformat()
            info=self._from_descriptor(p, name, data, now)
            info=self.upsert(info)      # giữ nguyên App ID đã có, cấp mới nếu chưa có
            self._write_descriptor(info)
            return info
        if (p/"src"/"main.c").exists() or (p/"CMakeLists.txt").exists():
            now=datetime.now(timezone.utc).isoformat()
            info=ProjectInfo(name=p.name, path=str(p), created_at=now, modified_at=now)
            info=self.upsert(info)   # engine cấp App ID riêng trước khi ghi descriptor
            self._write_descriptor(info); return info
        raise ValueError("Không phải project VXP.")
    def _from_descriptor(self, root, name, data, now):
        """Tạo ProjectInfo từ descriptor có sẵn để không mất App ID/metadata."""
        if data.get("kind")=="qeapp":
            native=data.get("template") in ("qeapp-native","qeapp-rust")
            rust=data.get("template")=="qeapp-rust"
            info=ProjectInfo(name=str(name),path=str(root),created_at=data.get("created_at") or now,modified_at=now,
                             app_name=data.get("app_name") or self.app_name_from_project(str(name)),
                             app_id=str(data.get("app_id") or "0"),
                             template_key=data.get("template") if data.get("template") in PROJECT_TEMPLATES else "qeapp",
                             kind="qeapp",
                             platform=("QEAPP (native ABI v6, Rust)" if rust else
                                       "QEAPP (native ABI v6)" if native else "QEAPP (.qe)"),
                             framework="VQEAF SDK",
                             language=("Rust (native .qen)" if rust else
                                       "C (native .qen)" if native else "QE (.qe)"),
                             package_name=data.get("package_name") or self.package_from_project_name(str(name)))
            return info
        screen=data.get("screen") or {}
        mre=data.get("mre") or {}
        def pick(key, default, caster=str):
            try: return caster(data.get(key, default))
            except (TypeError, ValueError): return default
        app_id="0"
        for candidate in (data.get("app_id"), data.get("appid"), mre.get("app_id"), mre.get("appid")):
            try:
                app_id=validate_app_id(candidate); break
            except (ValueError, TypeError): continue
        template=data.get("template", "qeapp-native")
        info=ProjectInfo(name=str(name), path=str(root), created_at=data.get("created_at") or now, modified_at=now,
                         app_name=data.get("app_name") or self.app_name_from_project(str(name)),
                         developer=data.get("developer") or "VXPstore",
                         ram_kb=pick("ram_kb", mre.get("ram_kb", "800")),
                         api_list=mre.get("api") or "File Audio ProMng",
                         app_id=app_id, template_key=template if template in PROJECT_TEMPLATES else "qeapp-native",
                         viewport_width=int(pick("viewport_width", screen.get("width", 240), int)),
                         viewport_height=int(pick("viewport_height", screen.get("height", 320), int)),
                         package_name=data.get("package_name") or self.package_from_project_name(str(name)),
                         layout_version=max(1, int(pick("layout_version", 1, int))),
                         template_version=str(data.get("template_version", "") or ""))
        info.aspect_ratio="4:3" if info.viewport_width > info.viewport_height else "3:4"
        info.platform=f"MRE VXP ({info.viewport_width}x{info.viewport_height})"
        return info
    def _write_descriptor(self, project):
        payload=self._descriptor_payload(project)
        project.descriptor.parent.mkdir(parents=True, exist_ok=True)
        project.descriptor.write_text(json.dumps(payload,ensure_ascii=False,indent=2),encoding="utf-8")
    def _descriptor_payload(self, project):
        if project.kind=="qeapp":
            manifest=qeapp_sdk.read_manifest(project.folder) or {}
            return {"format":"VQEAF QEAPP Project","format_version":1,"kind":"qeapp",
                    "engine_version":ENGINE_VERSION,"name":project.name,
                    "app_name":project.app_name,"app_id":project.app_id,
                    "template":project.template_key,"package_name":project.package_name,
                    "created_at":project.created_at,"modified_at":project.modified_at,
                    "qeapp":{"id":manifest.get("id",""),"entry":manifest.get("entry",""),
                             "format_version":manifest.get("format_version",1),
                             "package_basename":qeapp_sdk.package_name(project.folder)}}
        orientation="Landscape" if project.viewport_width > project.viewport_height else "Portrait"
        payload={"format":"VXPEngine VXP Project","format_version":2,"engine_version":ENGINE_VERSION,"name":project.name,"app_name":project.app_name,"developer":project.developer,"template":project.template_key,"template_version":project.template_version,"layout_version":project.layout_version,"created_at":project.created_at,"modified_at":project.modified_at,"screen":{"width":project.viewport_width,"height":project.viewport_height,"type":f"MRE QVGA {orientation}"},"mre":{"sdk_version":"3.0","api":project.api_list,"ram_kb":project.ram_kb,"imsi":project.imsi}}
        if project.descriptor.exists():     # giữ các trường lạ do bản khác ghi thêm
            try:
                old=json.loads(project.descriptor.read_text(encoding="utf-8"))
                if isinstance(old,dict):
                    for key,value in old.items():
                        if key not in payload: payload[key]=value
            except (OSError, ValueError): pass
        # App ID riêng của project — tài sản nhận dạng duy nhất mà project giữ.
        # Chứng thư/certid không bao giờ nằm ở đây, engine cấp lúc build.
        payload["app_id"]=project.app_id
        payload["signing"]={"owner":"VXPEngine","cert_id":project.cert_id,"app_id_source":"engine"}
        mre=payload.setdefault("mre",{})
        mre["app_id"]=project.app_id
        mre.pop("appid",None); mre.pop("certid",None)
        payload.pop("appid",None); payload.pop("certid",None)
        return payload
    @staticmethod
    def ensure_dtfe_runtime(project_path):
        return False, "VXPEngine VXP runtime OK"
