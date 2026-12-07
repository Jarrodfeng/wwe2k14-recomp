import json, sys
R = r'C:\Users\Jarrod\wwe2k14-recomp'
base = {"game_data_dir": R + r'\game_data\extracted', "user_data_dir": R + r'\out\s53\userdata_test',
        "first_run_done": True, "check_updates": False}
json.dump(base, open(R + r'\out\s53\set_data.json', 'w'), indent=2)
json.dump(dict(base, quick_start=True), open(R + r'\out\s53\set_quick.json', 'w'), indent=2)
# (no GAME data; S115 SLOTPC review: still a test save folder, the launcher moves a save it finds into a save slot)
json.dump({"first_run_done": True, "check_updates": False, "user_data_dir": R + r'\out\s53\userdata_test'}, open(R + r'\out\s53\set_nodata.json', 'w'), indent=2)
print(open(R + r'\out\s53\set_data.json').read())
