# Exports the mannequin, its rig and every clip to the game (models/mannequin_rigged.glb), and saves the open file. Set
# OUT to the game's assets/models/ before running it (exec(open(...).read(), {"OUT": "..."})).
import bpy
G = OUT.rstrip("/") + "/"
arm=bpy.data.objects["Mannequin"]; mesh=bpy.data.objects["Mannequin_Mesh"]
hid=arm.hide_get(); arm.hide_set(False); bpy.context.scene.frame_set(0)
arm.animation_data.action=None
for pb in arm.pose.bones: pb.location=(0,0,0); pb.rotation_quaternion=(1,0,0,0); pb.rotation_euler=(0,0,0)
bpy.ops.object.select_all(action='DESELECT')
arm.select_set(True); mesh.select_set(True); bpy.context.view_layer.objects.active=arm
bpy.ops.export_scene.gltf(filepath=G+"mannequin_rigged.glb", export_format='GLB', use_selection=True, export_yup=True,
  export_animations=True, export_animation_mode='ACTIONS', export_force_sampling=True, export_def_bones=False,
  export_image_format='JPEG', export_jpeg_quality=90, export_frame_range=False)
arm.hide_set(hid); bpy.ops.wm.save_mainfile()
