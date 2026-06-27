import json
import sys


def main() -> int:
    image_path = sys.argv[1] if len(sys.argv) > 1 else ""
    payload = {
        "image": image_path,
        "text": "钟馗让你前往测试坐标",
        "score": 0.91,
        "boxes": []
    }
    print(json.dumps(payload, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
