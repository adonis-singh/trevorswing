#!/usr/bin/env python3
"""Packages clip dictionaries (.ycd) and the web wings ped component as the DLC pack `trevorswing` and installs it for
GTA V Enhanced.

Route (docs/anim.md): RageOpenV.asi (anim/loader/build_rageopenv.sh) mounts <game>/newmods/ over
common:/, platform:/ and dlcpacks:/, allows OPEN (unencrypted) RPFs and skips the rpf.cache check. The pack is
  newmods/common/data/dlclist.xml            the game's update.rpf dlclist.xml + dlcpacks:/trevorswing/
  newmods/dlcpacks/trevorswing/dlc.rpf       OPEN RPF: setup2.xml, content.xml,
                                             x64/anim/ingame/clip_trevorswing.rpf (OPEN, the .ycd files),
                                             x64/models/cdimages/trevorswing_peds.rpf (OPEN: player_two_trevorswing/
                                             task_000_u.ydd + task_diff_000_a_uni.ytd, player_two_trevorswing.ymt,
                                             trevorswing_fx.ytd),
                                             common/data/player_two_trevorswing_shop.meta
The web wings files come from gta/plugin/tools/webwings.py (data/gta/webwings); the ped component route is mpheist's
trevor_heist (RPF_FILE of the cdimage + SHOP_PED_APPAREL_META_FILE naming player_two and the dlc name).
trevorswing_fx.ytd (the spider sense halo, gta/plugin/tools/spidersense_fx.py, data/gta/spidersense) streams from the
same cdimage by name (REQUEST_STREAMED_TEXTURE_DICT("trevorswing_fx")).
No original game file is modified. <game> is the directory of the instance GTA_INSTANCE (gta/harness/gtalock.py).

Usage:
  pack.py install <dict.ycd>...    build the pack from these dictionaries and install it with RageOpenV
  pack.py remove                   remove RageOpenV, its ini/log and newmods/
"""
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.append(str(ROOT / "gta" / "harness"))
import gtalock  # noqa: E402

GTA = gtalock.GAME
YCDTOOL = [str(ROOT / "data/tools/dotnet10/dotnet"), str(ROOT / "data/gta/ycdtool/ycdtool.dll")]  # project-local .NET 10 runtime
BUILD = ROOT / "data" / "anim" / "pack"
DLCLIST = ROOT / "data" / "anim" / "gtafiles" / "dlclist.xml"
WINGS = ROOT / "data" / "gta" / "webwings"
WINGS_PED = "player_two_trevorswing"
FX = ROOT / "data" / "gta" / "spidersense"
ASI = ROOT / "data" / "anim" / "build" / "RageOpenV.asi"

SETUP2 = """<?xml version="1.0" encoding="UTF-8"?>
<SSetupData>
  <deviceName>dlc_trevorswing</deviceName>
  <datFile>content.xml</datFile>
  <timeStamp>30/09/2026 12:00:00</timeStamp>
  <nameHash>trevorswing</nameHash>
  <contentChangeSets />
  <contentChangeSetGroups>
    <Item>
      <NameHash>GROUP_STARTUP</NameHash>
      <ContentChangeSets>
        <Item>TREVORSWING_STARTUP</Item>
      </ContentChangeSets>
    </Item>
  </contentChangeSetGroups>
  <startupScript />
  <scriptCallstackSize value="0" />
  <type>EXTRACONTENT_COMPAT_PACK</type>
  <order value="100" />
  <minorOrder value="0" />
  <isLevelPack value="false" />
  <dependencyPackHash />
  <requiredVersion />
  <subPackCount value="0" />
</SSetupData>
"""

CONTENT = """<?xml version="1.0" encoding="UTF-8"?>
<CDataFileMgr__ContentsOfDataFileXml>
  <disabledFiles />
  <includedXmlFiles />
  <includedDataFiles />
  <dataFiles>
    <Item>
      <filename>dlc_trevorswing:/%PLATFORM%/anim/ingame/clip_trevorswing.rpf</filename>
      <fileType>RPF_FILE</fileType>
      <overlay value="false" />
      <disabled value="true" />
      <persistent value="true" />
    </Item>
    <Item>
      <filename>dlc_trevorswing:/%PLATFORM%/models/cdimages/trevorswing_peds.rpf</filename>
      <fileType>RPF_FILE</fileType>
      <overlay value="false" />
      <disabled value="true" />
      <persistent value="true" />
    </Item>
    <Item>
      <filename>dlc_trevorswing:/common/data/player_two_trevorswing_shop.meta</filename>
      <fileType>SHOP_PED_APPAREL_META_FILE</fileType>
      <overlay value="false" />
      <disabled value="true" />
      <persistent value="false" />
    </Item>
  </dataFiles>
  <contentChangeSets>
    <Item>
      <changeSetName>TREVORSWING_STARTUP</changeSetName>
      <filesToDisable />
      <filesToEnable>
        <Item>dlc_trevorswing:/%PLATFORM%/anim/ingame/clip_trevorswing.rpf</Item>
        <Item>dlc_trevorswing:/%PLATFORM%/models/cdimages/trevorswing_peds.rpf</Item>
        <Item>dlc_trevorswing:/common/data/player_two_trevorswing_shop.meta</Item>
      </filesToEnable>
      <txdToLoad />
      <txdToUnload />
      <residentResources />
      <unregisterResources />
    </Item>
  </contentChangeSets>
  <patchFiles />
</CDataFileMgr__ContentsOfDataFileXml>
"""

INI = """[config]
console=false
[log]
info=true
mods=true
rpf=true
device=true
"""


def ycdtool(*args: str) -> None:
    subprocess.run([*YCDTOOL, *args], check=True)


# GTA hangs at the Trevor switch with a 143,189,016-byte trevorswing@class.ycd (claude-perchik, 2026-10-05); 133,077,573
# loaded: a dictionary past 128 MiB (134,217,728) is refused here.
DICT_LIMIT = 128 << 20


def build(ycds: list[Path]) -> Path:
    for y in ycds:
        assert y.stat().st_size < DICT_LIMIT, f"{y}: {y.stat().st_size} bytes, GTA's limit is {DICT_LIMIT}"
    shutil.rmtree(BUILD, ignore_errors=True)
    BUILD.mkdir(parents=True)
    (BUILD / "setup2.xml").write_text(SETUP2)
    (BUILD / "content.xml").write_text(CONTENT)
    clips = BUILD / "clip_trevorswing.rpf"
    ycdtool("rpf", str(clips), "OPEN", *[f"{y.name}={y}" for y in ycds])
    peds = BUILD / "trevorswing_peds.rpf"
    ycdtool("rpf", str(peds), "OPEN", f"{WINGS_PED}/task_000_u.ydd={WINGS / 'task_000_u.ydd'}",
            f"{WINGS_PED}/task_diff_000_a_uni.ytd={WINGS / 'task_diff_000_a_uni.ytd'}",
            f"{WINGS_PED}.ymt={WINGS / (WINGS_PED + '.ymt')}", f"trevorswing_fx.ytd={FX / 'trevorswing_fx.ytd'}")
    dlc = BUILD / "dlc.rpf"
    ycdtool("rpf", str(dlc), "OPEN", f"setup2.xml={BUILD / 'setup2.xml'}", f"content.xml={BUILD / 'content.xml'}",
            f"x64/anim/ingame/clip_trevorswing.rpf={clips}", f"x64/models/cdimages/trevorswing_peds.rpf={peds}",
            f"common/data/{WINGS_PED}_shop.meta={WINGS / (WINGS_PED + '_shop.meta')}")
    dlclist = DLCLIST.read_text()
    assert "dlcpacks:/trevorswing/" not in dlclist
    (BUILD / "dlclist.xml").write_text(dlclist.replace("\t</Paths>", "\t\t<Item>dlcpacks:/trevorswing/</Item>\n\t</Paths>"))
    return dlc


def install(ycds: list[Path]) -> None:
    dlc = build(ycds)
    mods = GTA / "newmods"
    shutil.rmtree(mods, ignore_errors=True)
    (mods / "common" / "data").mkdir(parents=True)
    (mods / "dlcpacks" / "trevorswing").mkdir(parents=True)
    shutil.copy2(BUILD / "dlclist.xml", mods / "common" / "data" / "dlclist.xml")
    shutil.copy2(dlc, mods / "dlcpacks" / "trevorswing" / "dlc.rpf")
    shutil.copy2(ASI, GTA / "RageOpenV.asi")
    (GTA / "RageOpenV.ini").write_text(INI)
    print(f"installed RageOpenV.asi and newmods/ with {[y.name for y in ycds]} and the web wings ({WINGS_PED})")


def remove() -> None:
    for f in ("RageOpenV.asi", "RageOpenV.ini", "RageOpenV.log"):
        (GTA / f).unlink(missing_ok=True)
    shutil.rmtree(GTA / "newmods", ignore_errors=True)
    print("removed RageOpenV and newmods/")


if __name__ == "__main__":
    if sys.argv[1] == "install":
        install([Path(p).resolve() for p in sys.argv[2:]])
    elif sys.argv[1] == "remove":
        remove()
    else:
        raise SystemExit(__doc__)
