"""Names used in the listings. 'confirmed' = read directly from the code; 'guess' = meaning inferred."""
C, G = 'confirmed', 'guess'

def _w(a): return (0x3fc000 if a >= 0xc000 else 0x3f8000) | a & 0x3fff
RAM = {_w(a): n for a, n in {
 0x8002:'set_link_rule', 0x8003:'set_difficulty', 0x8004:'set_qualify_time_limit', 0x8008:'set_attract_sound', 0x8009:'set_extra_laps',
 0x8016:'best_lap_record', 0xE000:'objects', 0xE010:'player_lateral', 0xE014:'player_segment', 0xE016:'player_distance',
 0xF040:'standings_unsorted', 0xF0A0:'standings_sorted', 0xF186:'ai_speed_reduction', 0xF188:'ai_speed_floor',
 0xF260:'engine_rpm', 0xF262:'wall_heading', 0xF246:'engine_torque', 0xF22E:'throttle_in', 0xF230:'brake_in', 0xF271:'spin_request', 0xF274:'big_crash_request',
 0xF370:'cars_by_track_position', 0xF600:'car_records', 0xFA00:'palette_queue', 0xFC00:'credited_game_flag', 0xFC01:'race_number',
 0xFC0A:'phase', 0xFC0B:'phase_done', 0xFC0C:'player_out', 0xFC0D:'race_position', 0xFC10:'limit_state', 0xFC12:'limit_step', 0xFC13:'position_limit',
 0xFC15:'race_position_bcd', 0xFC18:'total_time_bcd', 0xFC1C:'lap_time_bcd', 0xFC26:'laps_done', 0xFC27:'laps_left', 0xFC60:'speed_x10_kmh',
 0xFC76:'player_heading', 0xFC8E:'surface_code', 0xFC98:'spin_angle', 0xFC9A:'segment_count', 0xFC9C:'heading_table_ptr', 0xFCD0:'delta_table_ptr',
 0xFCA6:'auto_drive_flags', 0xFCE0:'gear', 0xFCE8:'transmission', 0xFCF2:'score_or_points_bcd', 0xFE00:'vblank_flag', 0xFE05:'track_index', 0xFE06:'random_seed',
 0xFE30:'buttons_pressed', 0xFE37:'output_bits', 0xFE3C:'steering_raw', 0xFE40:'accelerator', 0xFE44:'brake', 0xFE48:'steering',
 0xFE62:'machine_id', 0xFE63:'machine_count', 0xFE70:'next_phase', 0xFE74:'subphase', 0xFE84:'phase_timer', 0xFEB0:'credits', 0xFECF:'test_mode_flags', 0xFED1:'sound_queue',
}.items()}
RAM.update({0x2a3fc0:'shared_phase_x4', 0x2a3fc2:'main_ok_word', 0x2a3fc6:'sub_ok_word', 0x2a3fcb:'crash_flag', 0x2a3fcc:'shared_track_index',
 0x2a3fcd:'sub_test_request', 0x2a3fce:'sub_test_done', 0x2a3fe0:'camera_block', 0x2a3a00:'link_blocks', 0x2a1d20:'sub_sprite_list'})

CODE = {
 0x400:('crash_trap',C,'unused exceptions: flag the crash to the main loop'),
 0x4292:('queue_palette',C,'append a palette change to the queue at FA00'),
 0x7a34:('irq2_timer_adc',C,'timer: reads one analogue channel per interrupt'),
 0x7a8a:('irq4_vblank',C,'frame interrupt: sprites, palette, scroll, buttons, coins, sound'),
 0x7b1e:('irq6',C,'acknowledge only'), 0x7b2a:('copy_sprites',C,'copy finished sprite list to sprite RAM'),
 0x7bb0:('flush_palette_queue',C,''), 0x7e04:('flush_sound_queue',C,'one command byte per frame to E8017'),
 0x87b2:('merge_scenery',C,'insert the second CPU\'s sprites into the depth list'),
 0x8802:('build_sprites_race',C,'depth list to hardware sprites, race view with mirrors'), 0x8c98:('build_sprites_plain',C,''),
 0x8f38:('draw_text',C,''), 0x8f7e:('erase_text',G,''), 0x919c:('random',C,'seed*41 generator'), 0x931e:('queue_object_sprite',C,''),
 0x9504:('play_sound',C,'D0 = command; silent in attract unless set'), 0x99de:('reset',C,'reset vector target'), 0x9c18:('main_loop',C,''),
 0x9c4e:('phase_table',C,'16 phases'), 0x9c9a:('phase00_init',C,''), 0x9ccc:('phase01_logo',G,''), 0x9d26:('phase03_attract',G,''),
 0x9d64:('phase05_entry',G,''), 0x9dc8:('phase06_qualifying',C,''), 0xa1be:('phase07_qualifying_result',C,''), 0xa322:('phase09_race',C,''),
 0xa660:('phase10_between_races',C,'"PREPARE TO 2ND RACE"'), 0xa738:('phase11_wait_machines',G,''), 0xa792:('phase12_ranking',G,''), 0xa7d4:('phase15_test_mode',C,''),
 0xafcc:('wait_vblank',C,''), 0xb00c:('read_buttons',C,''), 0xb558:('agree_phase',C,'all linked machines adopt machine 1\'s phase'),
 0xb5d6:('read_controls',C,'steering, accelerator, brake to signed values'), 0xba9c:('draw_speed',C,'speed value / 10'), 0xb24c:('link_setup',G,''), 0xbef8:('request_phase',C,''),
 0xc414:('surface_test',C,'road, kerb or off-road from lateral position and segment'), 0xc60c:('run_objects',C,'32 slots of 0x80 at E000'), 0xc70a:('object_player',C,''),
 0xdbd4:('qualifying_start',C,''), 0xdbf8:('qualifying_update',C,''), 0xdc00:('player_update',C,''), 0xdd36:('grid_placement',C,''), 0xddfc:('race_countdown',C,''), 0xde18:('race_update',C,''),
 0xdf88:('sort_standings',C,'race position, every 4 frames'), 0xe0da:('player_car',C,'auto-drive or physics'), 0xe3be:('spin_rotation',C,''), 0xe46e:('send_camera',C,'to second CPU at 2A3FE0'),
 0xe4e4:('car_contact',C,'closer than 5 segments and 0x4B sideways'), 0xe62e:('advance_on_track',C,'laps, segment, camera'),
 0xea1c:('lap_and_rules',C,''), 0xea86:('limit_check',C,'position limit against distance'), 0xec74:('limit_out_check',C,'more than 0x32 segments behind: out'),
 0xf090:('qualifying_clock',C,'time limit and grid place'), 0xf1b8:('race_clock',C,''), 0xf3b2:('lap_finished',C,'lap time and record'), 0xf520:('add_points',C,''), 0xf53a:('take_points',C,''), 0xf674:('finish_view',G,''),
 0x119da:('spawn_opponents',C,''), 0x11ab2:('spawn_opponents_linked',C,''), 0x11cf8:('publish_opponents',C,'copy records to shared block'), 0x11de0:('opponent_move',C,'advance along segments'),
 0x11faa:('ai_normal',C,'follow line script, hold target speed'), 0x120a0:('ai_traffic',C,'overtake, block, brake, contact'), 0x124a6:('ai_crash_motion',C,''),
 0x1266a:('ai_pick_special',C,'random choice, each used once'), 0x1268a:('ai_retire_right',G,'pulls off after segment 12C0'), 0x1270c:('ai_retire_left',G,'pulls off after segment 1F00'),
 0x12772:('ai_pace_leader',C,'speed tied to the leading player (linked)'), 0x12b18:('ai_pace_player',C,'speed tied to player 1'), 0x1298c:('ai_aggressive',G,''),
 0x12c14:('cars_to_view',C,'read shared records, project, choose sprite'), 0x12f12:('sort_track_order',C,''), 0x12ff4:('nearest_cars',C,'three cars for engine sound'),
 0x13fd4:('test_mode',C,''), 0x15f1c:('physics',C,''), 0x15fba:('physics_inputs',C,''), 0x16030:('physics_engine_gearbox',C,''), 0x16496:('physics_slipstream',C,''),
 0x16520:('physics_drag',C,''), 0x16592:('physics_tyre_grip',C,''), 0x16794:('physics_drive_force',C,''), 0x16820:('physics_surface',C,''), 0x168b0:('physics_wall',C,''),
 0x16a9c:('physics_spin',C,''), 0x16b66:('physics_integrate',C,''), 0x16f72:('physics_speed_out',C,''),
}
SUB = {
 0x30d2:('sub_irq4_vblank',C,'road tables to road RAM, link transfers'), 0x3182:('link_mailbox',C,''), 0x3348:('sub_reset',C,''), 0x33b8:('sub_main_loop',C,'dispatch on shared phase'),
 0x370c:('sub_self_test',C,''), 0x3936:('load_track',C,''), 0x3a42:('spawn_scenery',C,'about 50 segments ahead'), 0x3c5a:('project_scenery',C,''), 0x4142:('title_objects',G,''),
}
DATA = {
 0xc096:('qualifying time to grid place, 16 BCD times',C), 0xc4ae:('kerb and surface zones, race circuit',C), 0xc4e4:('kerb and surface zones, qualifying circuit',C),
 0xd8b6:('position limits: place, distance pairs',C), 0xc63c:('object template list',C), 0x13ebe:('opponent speed settings by difficulty and transmission',C),
 0x13f68:('opponent behaviour by slot',C), 0x17274:('gear and torque tables',C), 0xfa74:('opponent line scripts: segment, lateral, speed',C),
}
