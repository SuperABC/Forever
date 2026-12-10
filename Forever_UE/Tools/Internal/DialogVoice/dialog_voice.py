"""给.script里的对话台词批量合成语音，并把文件名回写进每一句的"voice"字段。说明见同目录README.md。

用法：
  python dialog_voice.py <script或目录>... --voices <voices.json> [--backend azure|dummy] [--out <目录>]
                         [--format mp3|wav] [--dry-run] [--prune] [--delay 秒]

- 扫描每个.script里所有带"speaker"和"content"的对象(前台/后台台词、分支选项里嵌套的台词都算)。
- 只给纯字面量台词配音(content整个是一个"\"...\""字符串)；带表达式拼接的(比如里面有$$xxx)跳过并列出来。
- 文件名 = <脚本名>_<哈希>.<扩展名>，哈希包含后端、音色、语速、风格和台词文字：内容不变就不重新合成。
- 回写只改"voice"的值(没有就在这个对象末尾补一个)，原文件的注释、缩进、换行全部保留。
- azure后端读环境变量AZURE_SPEECH_KEY、AZURE_SPEECH_REGION，密钥不进仓库。
"""
import argparse
import hashlib
import json
import math
import os
import struct
import sys
import time
import urllib.error
import urllib.request
import wave
from pathlib import Path
from xml.sax.saxutils import escape


# ---------------- 带注释JSON的无损解析：记下每个对象、每个键的值在原文里的位置 ----------------

class Node:
    def __init__(self, kind, start, end, value=None, children=None):
        self.kind = kind          # "object" / "array" / "string" / "literal"
        self.start = start        # 值在原文里的起点(含)
        self.end = end            # 终点(不含)
        self.value = value        # string: 解码后的字符串；literal: 原文
        self.children = children  # object: [(key, keyStart, Node)]；array: [Node]


class Parser:
    def __init__(self, text):
        self.text = text
        self.pos = 0

    def error(self, message):
        line = self.text.count("\n", 0, self.pos) + 1
        raise ValueError(f"line {line}: {message}")

    def skip(self):
        text = self.text
        while self.pos < len(text):
            c = text[self.pos]
            if c in " \t\r\n":
                self.pos += 1
            elif text.startswith("//", self.pos):
                end = text.find("\n", self.pos)
                self.pos = len(text) if end < 0 else end + 1
            elif text.startswith("/*", self.pos):
                end = text.find("*/", self.pos + 2)
                if end < 0:
                    self.error("unterminated comment")
                self.pos = end + 2
            else:
                break

    def parse(self):
        self.skip()
        node = self.value()
        self.skip()
        if self.pos != len(self.text):
            self.error("trailing content")
        return node

    def value(self):
        self.skip()
        if self.pos >= len(self.text):
            self.error("unexpected end")
        c = self.text[self.pos]
        if c == "{":
            return self.obj()
        if c == "[":
            return self.arr()
        if c == '"':
            return self.string()
        return self.literal()

    def obj(self):
        start = self.pos
        self.pos += 1
        children = []
        self.skip()
        if self.text[self.pos] == "}":
            self.pos += 1
            return Node("object", start, self.pos, children=children)
        while True:
            self.skip()
            key_start = self.pos
            key = self.string()
            self.skip()
            if self.text[self.pos] != ":":
                self.error("expected ':'")
            self.pos += 1
            child = self.value()
            children.append((key.value, key_start, child))
            self.skip()
            c = self.text[self.pos]
            self.pos += 1
            if c == "}":
                return Node("object", start, self.pos, children=children)
            if c != ",":
                self.error("expected ',' or '}'")
            self.skip()
            if self.text[self.pos] == "}":  # 容忍尾逗号
                self.pos += 1
                return Node("object", start, self.pos, children=children)

    def arr(self):
        start = self.pos
        self.pos += 1
        items = []
        self.skip()
        if self.text[self.pos] == "]":
            self.pos += 1
            return Node("array", start, self.pos, children=items)
        while True:
            items.append(self.value())
            self.skip()
            c = self.text[self.pos]
            self.pos += 1
            if c == "]":
                return Node("array", start, self.pos, children=items)
            if c != ",":
                self.error("expected ',' or ']'")
            self.skip()
            if self.text[self.pos] == "]":
                self.pos += 1
                return Node("array", start, self.pos, children=items)

    def string(self):
        start = self.pos
        if self.text[self.pos] != '"':
            self.error("expected string")
        self.pos += 1
        while True:
            if self.pos >= len(self.text):
                self.error("unterminated string")
            c = self.text[self.pos]
            if c == "\\":
                self.pos += 2
                continue
            self.pos += 1
            if c == '"':
                break
        raw = self.text[start:self.pos]
        return Node("string", start, self.pos, value=json.loads(raw))

    def literal(self):
        start = self.pos
        while self.pos < len(self.text) and self.text[self.pos] not in ",}] \t\r\n/":
            self.pos += 1
        if self.pos == start:
            self.error("unexpected character")
        return Node("literal", start, self.pos, value=self.text[start:self.pos])


def walk_objects(node, out):
    if node.kind == "object":
        out.append(node)
        for _, _, child in node.children:
            walk_objects(child, out)
    elif node.kind == "array":
        for child in node.children:
            walk_objects(child, out)


def literal_text(expression):
    """表达式是一个纯字符串字面量("\"...\"")就返回里面的文字，否则返回None(有拼接/变量/运算)。"""
    expression = expression.strip()
    if len(expression) < 2 or expression[0] != '"' or expression[-1] != '"':
        return None
    inner = expression[1:-1]
    out = []
    i = 0
    while i < len(inner):
        c = inner[i]
        if c == "\\" and i + 1 < len(inner):
            out.append(inner[i + 1])
            i += 2
            continue
        if c == '"':
            return None  # 中间还有引号：是两个字面量拼起来的
        out.append(c)
        i += 1
    return "".join(out)


# ---------------- 合成后端 ----------------

class AzureBackend:
    name = "azure"

    def __init__(self, audio_format, delay):
        self.key = os.environ.get("AZURE_SPEECH_KEY", "")
        self.region = os.environ.get("AZURE_SPEECH_REGION", "")
        if not self.key or not self.region:
            sys.exit("azure backend needs environment variables AZURE_SPEECH_KEY and AZURE_SPEECH_REGION")
        self.output = "audio-24khz-48kbitrate-mono-mp3" if audio_format == "mp3" else "riff-24khz-16bit-mono-pcm"
        self.delay = delay
        self.last = 0.0

    def synthesize(self, text, voice, path):
        ssml_body = escape(text)
        if voice.get("style"):
            ssml_body = f"<mstts:express-as style='{escape(voice['style'])}'>{ssml_body}</mstts:express-as>"
        ssml_body = f"<prosody rate='{escape(voice.get('rate', '+0%'))}' pitch='{escape(voice.get('pitch', '+0%'))}'>{ssml_body}</prosody>"
        ssml = ("<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' "
                "xmlns:mstts='https://www.w3.org/2001/mstts' xml:lang='zh-CN'>"
                f"<voice name='{escape(voice['voice'])}'>{ssml_body}</voice></speak>")
        url = f"https://{self.region}.tts.speech.microsoft.com/cognitiveservices/v1"
        for attempt in range(5):
            wait = self.delay - (time.time() - self.last)
            if wait > 0:
                time.sleep(wait)
            self.last = time.time()
            request = urllib.request.Request(url, data=ssml.encode("utf-8"), method="POST", headers={
                "Ocp-Apim-Subscription-Key": self.key,
                "Content-Type": "application/ssml+xml",
                "X-Microsoft-OutputFormat": self.output,
                "User-Agent": "DialogVoice",
            })
            try:
                with urllib.request.urlopen(request, timeout=60) as response:
                    path.write_bytes(response.read())
                return
            except urllib.error.HTTPError as error:
                # 429免费层限流、5xx服务端临时错误：等一会儿再试；其它(401密钥错、400 SSML错)直接报错。
                if (error.code == 429 or error.code >= 500) and attempt < 4:
                    time.sleep(10 * (attempt + 1))
                    continue
                raise RuntimeError(f"azure HTTP {error.code}: {error.read()[:200]!r}")
            except (urllib.error.URLError, TimeoutError, ConnectionError) as error:
                # 连接超时/断网：退避重试，5次都失败才报错(已生成的文件留着，重跑时直接复用)。
                if attempt < 4:
                    print(f"  network error, retrying ({error})")
                    time.sleep(10 * (attempt + 1))
                    continue
                raise RuntimeError(f"azure network error: {error}")


class DummyBackend:
    """离线占位：按字数生成一段很轻的哔声WAV，用来在没有密钥时把流程跑通。"""
    name = "dummy"

    def __init__(self, audio_format, delay):
        if audio_format != "wav":
            sys.exit("dummy backend only writes wav (use --format wav)")

    def synthesize(self, text, voice, path):
        rate = 16000
        duration = max(0.5, 0.18 * len(text))
        pitch = float(voice.get("dummy_pitch", 220))
        frames = bytearray()
        for i in range(int(duration * rate)):
            t = i / rate
            envelope = min(1.0, t * 20, (duration - t) * 20)
            sample = 0.08 * envelope * math.sin(2 * math.pi * pitch * t)
            frames += struct.pack("<h", int(sample * 32767))
        with wave.open(str(path), "wb") as out:
            out.setnchannels(1)
            out.setsampwidth(2)
            out.setframerate(rate)
            out.writeframes(bytes(frames))


BACKENDS = {"azure": AzureBackend, "dummy": DummyBackend}


# ---------------- 主流程 ----------------

def collect_scripts(paths):
    scripts = []
    for path in paths:
        p = Path(path)
        if p.is_dir():
            scripts.extend(sorted(p.rglob("*.script")))
        elif p.suffix == ".script":
            scripts.append(p)
        else:
            sys.exit(f"not a .script file or directory: {path}")
    return scripts


def resolve_speaker(expression, stem, config):
    aliases = config.get("aliases", {}).get(stem, {})
    if expression in aliases:
        return aliases[expression]
    return literal_text(expression)


def voice_for(speaker, config):
    speakers = config.get("speakers", {})
    voice = dict(config.get("default", {}))
    if speaker in speakers:
        voice.update(speakers[speaker])
    return voice if voice.get("voice") else None


def process(script, args, config, backend, stats, used_files):
    raw = script.read_bytes()
    bom = raw.startswith(b"\xef\xbb\xbf")
    text = raw.decode("utf-8-sig")
    try:
        root = Parser(text).parse()
    except ValueError as error:
        print(f"  [skip file] {script}: {error}")
        return
    objects = []
    walk_objects(root, objects)
    out_dir = Path(args.out) if args.out else script.parent / "Voice"
    extension = "." + args.format
    edits = []  # (start, end, replacement)
    for obj in objects:
        fields = {key: (key_start, node) for key, key_start, node in obj.children}
        if "speaker" not in fields or "content" not in fields:
            continue
        speaker_node, content_node = fields["speaker"][1], fields["content"][1]
        if speaker_node.kind != "string" or content_node.kind != "string":
            continue
        line = text.count("\n", 0, obj.start) + 1
        stats["lines"] += 1
        words = literal_text(content_node.value)
        speaker = resolve_speaker(speaker_node.value, script.stem, config)
        if words is None or not words.strip():
            stats["dynamic"].append(f"{script.name}:{line} content={content_node.value}")
            continue
        voice = voice_for(speaker, config) if speaker is not None else None
        if voice is None:
            stats["no_voice"].append(f"{script.name}:{line} speaker={speaker_node.value}")
            continue
        digest = hashlib.sha1(json.dumps([backend.name, voice, words, args.format],
                                         ensure_ascii=False, sort_keys=True).encode("utf-8")).hexdigest()[:12]
        file_name = f"{script.stem}_{digest}{extension}"
        used_files.add((out_dir.resolve(), file_name))
        target = out_dir / file_name
        if target.exists():
            stats["cached"] += 1
        elif args.dry_run:
            stats["would_generate"] += 1
        else:
            out_dir.mkdir(parents=True, exist_ok=True)
            temp = target.with_suffix(target.suffix + ".part")
            backend.synthesize(words, voice, temp)
            temp.replace(target)
            stats["generated"] += 1
            print(f"  + {file_name}  [{speaker}] {words}")
        # voice是表达式，文件名要带内层引号："voice": "\"xxx.mp3\""
        new_value = json.dumps(json.dumps(file_name, ensure_ascii=False), ensure_ascii=False)
        if "voice" in fields:
            node = fields["voice"][1]
            if text[node.start:node.end] != new_value:
                edits.append((node.start, node.end, new_value))
        else:
            # 在对象最后一个字段后面补一个"voice"(放在右花括号前，空白原样保留)。
            last_end = obj.children[-1][2].end
            edits.append((last_end, last_end, f', "voice": {new_value}'))
    if edits and not args.dry_run:
        for start, end, replacement in sorted(edits, reverse=True):
            text = text[:start] + replacement + text[end:]
        data = text.encode("utf-8")
        script.write_bytes((b"\xef\xbb\xbf" if bom else b"") + data)
        stats["files_changed"] += 1
    stats["voice_edits"] += len(edits)


def prune(used_files, scripts, args):
    """删掉输出目录里属于这些脚本(文件名以<脚本名>_开头)但已经没人引用的旧语音。"""
    removed = 0
    dirs = {(Path(args.out) if args.out else s.parent / "Voice").resolve() for s in scripts}
    stems = {s.stem for s in scripts}
    for directory in dirs:
        if not directory.is_dir():
            continue
        for file in directory.iterdir():
            if not file.is_file() or file.suffix not in (".mp3", ".wav", ".ogg"):
                continue
            stem = file.name.rsplit("_", 1)[0]
            if stem in stems and (directory, file.name) not in used_files:
                file.unlink()
                removed += 1
    return removed


def main():
    parser = argparse.ArgumentParser(description="Synthesize dialog voices for .script files and write the voice field back.")
    parser.add_argument("paths", nargs="+", help=".script files or folders (searched recursively)")
    parser.add_argument("--voices", required=True, help="speaker -> voice mapping json, see README")
    parser.add_argument("--backend", choices=sorted(BACKENDS), default="azure")
    parser.add_argument("--out", help="output folder for audio files (default: <script folder>/Voice)")
    parser.add_argument("--format", choices=["mp3", "wav"], default="mp3")
    parser.add_argument("--dry-run", action="store_true", help="only report, do not synthesize or edit scripts")
    parser.add_argument("--prune", action="store_true", help="delete audio files of these scripts that are no longer referenced")
    parser.add_argument("--delay", type=float, default=3.2, help="seconds between azure requests (free tier allows 20 per minute)")
    args = parser.parse_args()

    config = json.loads(Path(args.voices).read_text(encoding="utf-8-sig"))  # 兼容记事本/PowerShell写出的带BOM文件
    scripts = collect_scripts(args.paths)
    if args.dry_run:
        # 只报告：不连后端(不需要密钥)，名字照样参与哈希，报告出的"已有/要生成"和真跑一致。
        backend = type("DryRunBackend", (), {"name": args.backend})()
    else:
        backend = BACKENDS[args.backend](args.format, args.delay)
    stats = {"lines": 0, "cached": 0, "generated": 0, "would_generate": 0, "voice_edits": 0, "files_changed": 0,
             "dynamic": [], "no_voice": []}
    used_files = set()
    for script in scripts:
        print(f"{script}")
        process(script, args, config, backend, stats, used_files)
    removed = prune(used_files, scripts, args) if args.prune and not args.dry_run else 0

    print()
    print(f"dialog lines: {stats['lines']}, generated: {stats['generated']}, cached: {stats['cached']}"
          + (f", would generate: {stats['would_generate']}" if args.dry_run else "")
          + f", voice fields changed: {stats['voice_edits']} in {stats['files_changed']} files, pruned: {removed}")
    if stats["dynamic"]:
        print(f"skipped {len(stats['dynamic'])} lines whose content is not a plain literal:")
        for item in stats["dynamic"]:
            print("  " + item)
    if stats["no_voice"]:
        print(f"skipped {len(stats['no_voice'])} lines whose speaker has no voice in {args.voices}:")
        for item in stats["no_voice"]:
            print("  " + item)


if __name__ == "__main__":
    main()
