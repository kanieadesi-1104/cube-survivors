import unreal
for name in ('/Game/ThirdParty/Quaternius/Sword/Sword_Long','/Game/ThirdParty/Quaternius/Rifle/Rifle_Automatic'):
    m=unreal.load_asset(name)
    unreal.log('WEAPON_BOUNDS '+name+' '+str(m.get_bounding_box()))
