"""Run inside a content-only UE editor using the installed, reflected component types."""
import unreal as ue


def check(value, why):
    if not value:
        raise RuntimeError(why)


def property_value(x, key):
    return x.get_editor_property(key)


def unpack(value):
    if isinstance(value, tuple):
        if value and isinstance(value[0], bool):
            check(value[0], 'unsuccessful reflected call')
            return value[1:]
        return value
    return (value,)


def solve():
    span = ue.SpanAdvisorComponent()
    # Two beams with fixed endpoints and a midspan joint. All arguments use the same
    # properties exposed by Blueprint make-struct nodes, without any game C++ code.
    joints = []
    for i in range(3):
        joint = ue.SpanJoint()
        joint.set_editor_property('id', i)
        joint.set_editor_property('position', ue.Vector(i*400., 0., 0.))
        joint.set_editor_property('fixed', i != 1)
        joints.append(joint)
    members, options = [], []
    for i in range(2):
        rod = ue.SpanMember()
        rod.set_editor_property('id', i+31)
        rod.set_editor_property('a', i)
        rod.set_editor_property('b', i+1)
        members.append(rod)
        option = ue.SpanUpgrade()
        steel = ue.SpanSection()
        steel.set_editor_property('bending_k_nm', 190.)
        option.set_editor_property('member_id', 31+i)
        option.set_editor_property('replacement', steel)
        option.set_editor_property('extra_cost', 7)
        options.append(option)
    load = ue.SpanLoad()
    load.set_editor_property('id', 1)
    load.set_editor_property('force_kn', ue.Vector(0., 0., -45.))
    case = ue.SpanLoadCase()
    case.set_editor_property('loads', [load])
    q = ue.SpanAdvisorQuery()
    for key, data in dict(joints=joints, base_members=members, options=options, cases=[case],
                          base_cost=8, budget=22, source_revision=25, explore_all=True).items():
        q.set_editor_property(key, data)
    check(span.start_search(q, False), span.get_last_error())
    check(span.get_total_count() == 4, 'expected four material schedules')
    for i in range(15):
        span.step_search(1, 1.5)
        if span.get_progress() == 1.:
            break
    check(span.get_work_done() == 12, 'work count')
    check(span.get_choice_count() > 0, 'affordable design')
    answer, rods = unpack(span.get_recommendation(25, 0))
    check(len(rods) == 2 and property_value(answer, 'cost') == 22, 'expected two reinforced spans')
    check(not span.get_recommendation(26, 0), 'old result rejected')
    locked, = unpack(span.filter_choices(25, [31], []))
    check(property_value(locked, 'matching_count') == 2, 'two matching designs')
    check(property_value(locked, 'pass_count') == 0, 'pinned weak beam rejected')
    span.cancel_search()
    check(span.get_choice_count() == 0, 'cancelled')
    ue.log('SPANADVISOR_KIT_PASS masks=4 units=12 cost=22 stale=blocked pinned=2')


solve()
