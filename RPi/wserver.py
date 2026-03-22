from flask import Flask
from flask import render_template
from flask import jsonify
from flask import Response
from flask import request, redirect

import db
import hike

app = Flask(__name__)
hdb = db.HubDatabase()



@app.route('/sessions')
def get_sessions():
    sessions = hdb.get_sessions() 
    sessions = list(map(lambda s: hike.to_list(s), sessions))
    print(sessions)
    return jsonify(sessions)

@app.route('/sessions/<id>')
def get_session_by_id(id):
    session = hdb.get_session(id)
    return jsonify(hike.to_list(session))

@app.route('/sessions/<id>/delete')
def delete_session(id):
    hdb.delete(id)
    print(f'DELETED SESSION WITH ID: {id}')
    return Response(status=202)
    
@app.route('/sessions/<id>/map')
def get_session_map(id):
    session = hdb.get_session(id)
    coords = hdb.get_route_points(id)  # new db method needed
    return render_template('map.html', session=session, coords=coords)
    
@app.route('/sessions/<id>/coords')  # this is what the JavaScript fetch() calls
def get_session_coords(id):
    coords = hdb.get_route_points(id)
    return jsonify([list(row) for row in coords])
    
@app.route('/settings', methods=['POST'])
def update_settings():
    weight = request.form.get('weight', type=float)
    if weight:
        hdb.update_user_weight(weight)
    return redirect('/')
    
@app.route('/')
def get_home():
    # 1. Fetch data from DB
    sessions = hdb.get_sessions() 
    current_weight = hdb.get_user_weight() 
    
    # 2. Pass it to the HTML template
    # 'weight' on the left is the name inside home.html
    # 'current_weight' on the right is the variable from hdb.get_user_weight()
    return render_template('home.html', sessions=sessions, weight=current_weight)

if __name__ == "__main__":
    app.run('0.0.0.0', debug=True)
